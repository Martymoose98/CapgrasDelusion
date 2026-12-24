#include "libtp/res/ResourceLoader.h"

#include <algorithm>
#include <filesystem>
#include <utility>

#include "capgras/Log.h"
#include "capgras/Stopwatch.h"
#include "libtp/res/DecompressZstd.h"

namespace tp::res
{

using State = ResourcePack::State;

// ---- JobThreads ----------------------------------------------------------------------------------------------------

bool JobThreads::Start(const char* Name, size_t Count)
{
    m_bStopping = false;

    while (m_Threads.size() < Count)
    {
        auto New = std::make_unique<thread::Thread>();

        if (!New->Start(&ThreadEntry, this, Name))
        {
            return false;
        }

        m_Threads.push_back(std::move(New));
    }

    return true;
}

void JobThreads::Push(std::function<void(void)> Job)
{
    m_Lock.Lock();
    m_Jobs.push_back(std::move(Job));
    m_Lock.Unlock();
    m_Wake.NotifyOne();
}

void JobThreads::Stop(void)
{
    m_Lock.Lock();
    m_bStopping = true;
    m_Lock.Unlock();
    m_Wake.NotifyAll();

    for (const std::unique_ptr<thread::Thread>& Running : m_Threads)
    {
        Running->Join();
    }

    m_Threads.clear();
}

void JobThreads::ThreadEntry(void* Argument)
{
    static_cast<JobThreads*>(Argument)->ThreadMain();
}

void JobThreads::ThreadMain(void)
{
    while (true)
    {
        m_Lock.Lock();

        while (m_Jobs.empty() && !m_bStopping)
        {
            m_Wake.Wait(m_Lock);
        }

        if (m_Jobs.empty())
        {
            m_Lock.Unlock();
            return;
        }

        const std::function<void(void)> Job = std::move(m_Jobs.front());
        m_Jobs.pop_front();
        m_Lock.Unlock();

        Job();
    }
}

LoadTimes LoadTimes::operator-(const LoadTimes& Before) const noexcept
{
    return { m_PackCount - Before.m_PackCount,         m_StoredBytes - Before.m_StoredBytes,
             m_Bytes - Before.m_Bytes,                 m_ReadSeconds - Before.m_ReadSeconds,
             m_UnpackSeconds - Before.m_UnpackSeconds, m_CreateSeconds - Before.m_CreateSeconds,
             m_SetupSeconds - Before.m_SetupSeconds };
}

// ---- ResourceLoader ------------------------------------------------------------------------------------------------

ResourceLoader::~ResourceLoader(void)
{
    Finalize();
}

bool ResourceLoader::Initialize(const ResourceFactory& Factory, const char* DataFolder, const char* LooseFolder, std::string& Error)
{
    static constexpr size_t kUnpackThreads = 3; // 0x14086D30C

    m_pFactory = &Factory;
    m_LooseFolder = LooseFolder;
    m_bFinalizing = false;

    // Retail does not look whether the archives opened and goes on with single files (0x14086D2E9). Differs on purpose: where that folder is
    // missing as well, the game's folder is a wrong one, and it is better to say so.
    if (!m_Archives.OpenBase(DataFolder, Error) && !std::filesystem::is_directory(LooseFolder))
    {
        return false;
    }

    return m_LoadThread.Start("ResLoad") && m_SetupThread.Start("ResSetup") && m_ReleaseThread.Start("ResRelease") &&
           m_UnpackThreads.Start("ResDecompress", kUnpackThreads);
}

void ResourceLoader::Finalize(void)
{
    m_bFinalizing = true;
    m_LoadThread.Stop();
    m_UnpackThreads.Stop();
    m_SetupThread.Stop();
    m_ReleaseThread.Stop();

    // A pack holds handles to others, so all of them let go before the first one is deleted.
    for (const auto& [Hash, Pack] : m_Packs)
    {
        Pack->ReleaseResources();
    }

    // Singletons still hold some, like the level's, and let go only when the process ends.
    for (auto& [Hash, Pack] : m_Packs)
    {
        ResourcePack::Abandon(std::move(Pack));
    }

    m_Packs.clear();
    m_Finished.clear();
    m_Waiting.clear();
    m_Unused = {};
}

LoadTimes ResourceLoader::GetTimes(void)
{
    const std::lock_guard<std::mutex> Guard(m_TimesLock);

    return m_Times;
}

fnd::SharedHandle<ResourcePack> ResourceLoader::LoadByHash(uint32_t NameHash)
{
    const char* const pName = m_Archives.FindName(NameHash);

    if (pName == nullptr)
    {
        capgras::Log("no archive has a file with the hash 0x%08X", NameHash);
        return {};
    }

    return Load(fnd::HashTextPtr(NameHash, pName));
}

fnd::SharedHandle<ResourcePack> ResourceLoader::Load(const fnd::HashTextPtr& Name)
{
    if (Name.GetText() == nullptr || m_bFinalizing)
    {
        return {};
    }

    fnd::SharedHandle<ResourcePack> Handle;
    bool IsNew = false;

    {
        const std::lock_guard<std::mutex> Guard(m_PacksLock);
        std::unique_ptr<ResourcePack>& Pack = m_Packs[Name.GetHash()];

        if (Pack == nullptr)
        {
            Pack = std::make_unique<ResourcePack>(Name, this);
            Pack->SetState(State::ReqLoad);
            IsNew = true;
        }

        Handle = fnd::SharedHandle<ResourcePack>(Pack.get());
    }

    if (IsNew)
    {
        m_LoadThread.Push([this, Pack = Handle.Get()](void) { ReadPack(*Pack); });
    }

    return Handle;
}

void ResourceLoader::RequestRelease(ResourcePack& Pack)
{
    if (m_bFinalizing)
    {
        return;
    }

    const std::lock_guard<std::mutex> Guard(m_ListsLock);

    // Let go, asked for and let go again within three updates: once is enough, and twice would outlive the pack.
    for (const PackList& List : m_Unused)
    {
        if (std::find(List.begin(), List.end(), &Pack) != List.end())
        {
            return;
        }
    }

    m_Unused[m_UnusedIndex].push_back(&Pack);
}

/** @brief A single file in the developer's folder. 0x14086D720 (read). */
void ResourceLoader::ReadLoose(ResourcePack& Pack, std::vector<uint8_t>& Bytes, std::string& Error) const
{
    fs::File Loose;
    const std::string Path = m_LooseFolder + Pack.GetName().GetText();

    if (!Loose.Open(Path.c_str()))
    {
        Error = "there are no archives, and no file " + Path;
        return;
    }

    Bytes.resize(static_cast<size_t>(Loose.GetSize()));
    Bytes.resize(Loose.Read(Bytes.data(), Bytes.size()));
}

/** @brief On the thread "ResLoad", in the order in which the packs were asked for: 0x14086D960 with 0x14086C6B0 (read). */
void ResourceLoader::ReadPack(ResourcePack& Pack)
{
    const auto [pArchive, pFile] = m_Archives.Find(Pack.GetName());
    std::vector<uint8_t> Bytes;
    std::string Error;
    Pack.SetState(State::LoadFile);

    if (m_bFinalizing)
    {
        CreatePack(Pack, {}, "the program ends", 0.0);
        return;
    }

    if (pFile != nullptr && pArchive->IsPacked(*pFile))
    {
        ReadPieces(Pack, *pArchive, *pFile);
        return;
    }

    // Single files are not looked for as long as there are archives: 0x14086E860 (read) decides it for all files alike.
    if (!m_Archives.HasBase())
    {
        ReadLoose(Pack, Bytes, Error);
    }
    else if (pFile == nullptr)
    {
        Error = "not in any archive";
    }
    else
    {
        pArchive->ReadFile(*pFile, Bytes, Error);
    }

    m_UnpackThreads.Push([this, &Pack, Read = std::make_shared<std::vector<uint8_t>>(std::move(Bytes)), Error](void)
                         { CreatePack(Pack, std::move(*Read), Error, 0.0); });
}

/** @brief The job for "ResDecompress" is there before the first piece is. */
void ResourceLoader::ReadPieces(ResourcePack& Pack, AssetArchive& Archive, const tpArchiveFileParam::File& File)
{
    struct Transfer
    {
        explicit Transfer(PieceBudget& Budget) noexcept : m_Stream(Budget) {}

        PieceStream m_Stream;
        std::string m_ReadError; // written before the end of the stream, and read after it
    };

    const auto Shared = std::make_shared<Transfer>(m_PieceBudget);
    m_UnpackThreads.Push([this, &Pack, Size = File.GetUnpackedSize(), Shared](void)
                         { UnpackPack(Pack, Size, Shared->m_Stream, Shared->m_ReadError); });

    double Seconds = 0.0;
    capgras::Stopwatch Watch;

    const auto PassOn = [&Shared, &Seconds, &Watch](PieceStream::Piece&& Piece)
    {
        Seconds += Watch.GetSeconds();
        Shared->m_Stream.Put(std::move(Piece)); // may wait for those who unpack
        Watch.Restart();

        return true;
    };

    Archive.ReadStored(File, PieceBudget::kLargestPiece, PassOn, Shared->m_ReadError);
    Shared->m_Stream.End();

    const std::lock_guard<std::mutex> Guard(m_TimesLock);
    m_Times.m_ReadSeconds += Seconds;
    m_Times.m_StoredBytes += File.m_StoredSize;
}

/** @brief On a thread "ResDecompress", while the rest of the file is still read. 0x14086BF00 (read). */
void ResourceLoader::UnpackPack(ResourcePack& Pack, uint64_t Size, PieceStream& Stream, const std::string& ReadError)
{
    std::vector<uint8_t> Bytes(static_cast<size_t>(Size));
    DecompressZstd Unpacker;
    Unpacker.Allocate(DecompressZstd::kWorkspaceSize);
    Unpacker.Begin(Bytes.data(), Bytes.size());

    double Seconds = 0.0;
    bool IsIntact = true;

    // To the end in any case: whoever reads waits for the pieces to be free again.
    for (PieceStream::Piece Next = Stream.Take(); !Next.empty(); Next = Stream.Take())
    {
        const capgras::Stopwatch Watch;
        IsIntact = IsIntact && Unpacker.Write(Next.data(), Next.size());
        Seconds += Watch.GetSeconds();
    }

    std::string Error = ReadError;

    if (Error.empty() && (!IsIntact || !Unpacker.IsComplete()))
    {
        Error = "damaged zstd frame";
    }

    CreatePack(Pack, std::move(Bytes), std::move(Error), Seconds);
}

/** @brief On a thread "ResDecompress": the pack is taken apart and counts as loaded. 0x14086DE50 (read). */
void ResourceLoader::CreatePack(ResourcePack& Pack, std::vector<uint8_t>&& Bytes, std::string Error, double UnpackSeconds)
{
    const size_t Size = Bytes.size();
    const capgras::Stopwatch Watch;
    Pack.SetState(State::CreateAsset);

    if (Error.empty() && Pack.Load(std::move(Bytes), Error))
    {
        Pack.CreateResources(*m_pFactory);
        Pack.SetState(State::Loaded);
    }
    else
    {
        if (!m_bFinalizing)
        {
            capgras::Log("%s: %s", Pack.GetName().GetText(), Error.c_str());
        }

        Pack.SetState(State::LoadFailed);
    }

    {
        const std::lock_guard<std::mutex> Guard(m_TimesLock);
        ++m_Times.m_PackCount;
        m_Times.m_Bytes += Size;
        m_Times.m_UnpackSeconds += UnpackSeconds;
        m_Times.m_CreateSeconds += Watch.GetSeconds();
    }

    const std::lock_guard<std::mutex> Guard(m_ListsLock);
    m_Finished.push_back(&Pack);
}

/** @brief 0x14086E8D0 (read): asks for the packs this one depends on. */
void ResourceLoader::FinishLoading(ResourcePack& Pack)
{
    if (Pack.GetState() != State::Loaded)
    {
        Pack.SetState(State::ErrorNotFound);
        return;
    }

    Pack.SetState(State::WaitDepend);

    for (ResourcePack::Depend& Needed : Pack.GetDepends())
    {
        Needed.m_Pack = Load(Needed.m_Name);
    }

    m_Waiting.push_back(&Pack);
}

/**
 * @brief 0x1407B93D0 (read): goes on once every needed pack is ready, and fails with the first that failed.
 * @return whether the pack still waits.
 */
bool ResourceLoader::AdvanceWaiting(ResourcePack& Pack)
{
    for (const ResourcePack::Depend& Needed : Pack.GetDepends())
    {
        // Differs from retail on purpose: 0x1407B93D0 reads the state twice, first whether it is Ready and then whether it is below that. When
        // the setup thread makes it Ready in between, the pack counts as failed, and all that need it. Ours reads it once.
        const State Now = Needed.m_Pack ? Needed.m_Pack->GetState() : State::ErrorNotFound;

        if (Now == State::Ready)
        {
            continue;
        }

        if (Now < State::Ready)
        {
            return true;
        }

        capgras::Log("%s: needs %s, which is not there", Pack.GetName().GetText(), Needed.m_Name.GetText());
        Pack.SetState(State::ErrorNotFoundDependResource);

        return false;
    }

    Pack.SetState(State::ReqInit);
    m_SetupThread.Push(
        [this, &Pack](void)
        {
            const capgras::Stopwatch Watch;
            Pack.SetState(State::Init);
            Pack.InitResources();

            {
                const std::lock_guard<std::mutex> Guard(m_TimesLock);
                m_Times.m_SetupSeconds += Watch.GetSeconds();
            }

            Pack.SetState(State::Complete);
            Pack.SetState(State::Ready); // when retail tells the two apart is not read yet
        });

    return false;
}

/** @brief The first part of 0x14086DFB0 (read). */
void ResourceLoader::ReleaseUnused(void)
{
    PackList Oldest;

    {
        const std::lock_guard<std::mutex> Guard(m_ListsLock);
        m_UnusedIndex = (m_UnusedIndex + 1) % kReleaseDelay;
        Oldest.swap(m_Unused[m_UnusedIndex]);
    }

    for (ResourcePack* Pack : Oldest)
    {
        const State Now = Pack->GetState();
        const bool IsSettled = Now == State::WaitDepend || Now == State::Ready || Now == State::ErrorNotFound ||
                               Now == State::ErrorNotFoundDependResource;

        if (!IsSettled)
        {
            const std::lock_guard<std::mutex> Guard(m_ListsLock);
            m_Unused[m_UnusedIndex].push_back(Pack);

            continue;
        }

        const std::lock_guard<std::mutex> Guard(m_PacksLock);
        const auto Found = m_Packs.find(Pack->GetName().GetHash());

        // Somebody asked for it again.
        if (Pack->GetHandleCount() > 0 || Found == m_Packs.end())
        {
            continue;
        }

        std::erase(m_Waiting, Pack);
        Pack->SetState(State::ReqRelease);
        const std::shared_ptr<ResourcePack> Owned = std::move(Found->second);
        m_Packs.erase(Found);

        m_ReleaseThread.Push(
            [Owned](void)
            {
                Owned->SetState(State::Release);
                Owned->ReleaseResources();
                Owned->SetState(State::Destroy);
            });
    }
}

void ResourceLoader::Update(void)
{
    ReleaseUnused();

    PackList Finished;

    {
        const std::lock_guard<std::mutex> Guard(m_ListsLock);
        Finished.swap(m_Finished);
    }

    for (ResourcePack* Pack : Finished)
    {
        FinishLoading(*Pack);
    }

    std::erase_if(m_Waiting, [this](ResourcePack* Pack) { return !AdvanceWaiting(*Pack); });
}

} // namespace tp::res
