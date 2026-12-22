#include "libtp/res/ResourceLoader.h"

#include <algorithm>

#include "capgras/Log.h"
#include "capgras/Stopwatch.h"

namespace tp::res
{

using State = ResourcePack::State;

// ---- JobThread -----------------------------------------------------------------------------------------------------

bool JobThread::Start(const char* Name)
{
    m_bStopping = false;
    m_bRunning = m_Thread.Start(&ThreadEntry, this, Name);

    return m_bRunning;
}

void JobThread::Push(std::function<void(void)> Job)
{
    m_Lock.Lock();
    m_Jobs.push_back(std::move(Job));
    m_Lock.Unlock();
    m_Wake.NotifyOne();
}

void JobThread::Stop(void)
{
    if (!m_bRunning)
    {
        return;
    }

    m_Lock.Lock();
    m_bStopping = true;
    m_Lock.Unlock();
    m_Wake.NotifyOne();

    m_Thread.Join();
    m_bRunning = false;
}

void JobThread::ThreadEntry(void* Argument)
{
    static_cast<JobThread*>(Argument)->ThreadMain();
}

void JobThread::ThreadMain(void)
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
    return { m_PackCount - Before.m_PackCount,         m_Bytes - Before.m_Bytes,
             m_ReadSeconds - Before.m_ReadSeconds,     m_UnpackSeconds - Before.m_UnpackSeconds,
             m_CreateSeconds - Before.m_CreateSeconds, m_SetupSeconds - Before.m_SetupSeconds };
}

// ---- ResourceLoader ------------------------------------------------------------------------------------------------

ResourceLoader::~ResourceLoader(void)
{
    Finalize();
}

bool ResourceLoader::Initialize(const ResourceFactory& Factory, const char* DataFolder, const char* LooseFolder, std::string& Error)
{
    m_pFactory = &Factory;
    m_LooseFolder = LooseFolder;
    m_bFinalizing = false;

    return m_Archives.OpenBase(DataFolder, Error) && m_LoadThread.Start("ResLoad") && m_SetupThread.Start("ResSetup") &&
           m_ReleaseThread.Start("ResRelease");
}

void ResourceLoader::Finalize(void)
{
    m_bFinalizing = true;
    m_LoadThread.Stop();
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
        m_LoadThread.Push([this, Pack = Handle.Get()](void) { LoadPack(*Pack); });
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

/** @brief The bytes of a pack: from the developer's folder (0x14086D720, read), or from the archives (0x14086D960, read). */
bool ResourceLoader::ReadPack(ResourcePack& Pack, std::vector<uint8_t>& Bytes, std::string& Error, ReadTimes& Times)
{
    fs::File Loose;

    if (!m_LooseFolder.empty() && Loose.Open((m_LooseFolder + Pack.GetName().GetText()).c_str()))
    {
        Bytes.resize(static_cast<size_t>(Loose.GetSize()));

        return Loose.Read(Bytes.data(), Bytes.size()) == Bytes.size();
    }

    const AssetArchiveContainer::FoundFile Found = m_Archives.Find(Pack.GetName());

    if (Found.m_pFile == nullptr)
    {
        Error = "not in any archive";
        return false;
    }

    return Found.m_pArchive->ReadFile(*Found.m_pFile, Bytes, Error, &Times);
}

/** @brief On the thread "ResLoad". */
void ResourceLoader::LoadPack(ResourcePack& Pack)
{
    std::vector<uint8_t> Bytes;
    std::string Error;
    Pack.SetState(State::LoadFile);

    ReadTimes Times;
    const bool IsRead = ReadPack(Pack, Bytes, Error, Times);
    const size_t Size = Bytes.size();
    const capgras::Stopwatch Watch;
    Pack.SetState(State::CreateAsset);

    if (IsRead && Pack.Load(std::move(Bytes), Error))
    {
        Pack.CreateResources(*m_pFactory);
        Pack.SetState(State::Loaded);
    }
    else
    {
        capgras::Log("%s: %s", Pack.GetName().GetText(), Error.c_str());
        Pack.SetState(State::LoadFailed);
    }

    {
        const std::lock_guard<std::mutex> Guard(m_TimesLock);
        ++m_Times.m_PackCount;
        m_Times.m_Bytes += Size;
        m_Times.m_ReadSeconds += Times.m_ReadSeconds;
        m_Times.m_UnpackSeconds += Times.m_UnpackSeconds;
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
