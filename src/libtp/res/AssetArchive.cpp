#include "libtp/res/AssetArchive.h"

#include <algorithm>
#include <cstring>
#include <span>

#include "capgras/ByteRange.h"
#include "libtp/res/DecompressZstd.h"

namespace tp::res
{

static constexpr int32_t kMaxPath = 256;
static constexpr uint32_t kMaxOffsetShift = 31; // ours: beyond it an offset would not fit 64 bits
static constexpr uint64_t kSmallestRead = 0x10000; // ours: less than this is not worth a second trip to the disk

/**
 * @brief The payload of the BXON that fills Bytes, or null. Retail's three tests (big enough, right type, payload not null) and our
 * bounds check.
 */
template <typename T>
static const T* GetDocumentPayload(const std::vector<uint8_t>& Bytes) noexcept
{
    if (!xon::IsBxon(capgras::ByteRange(Bytes.data(), Bytes.size()), Bytes.data(), sizeof(T)))
    {
        return nullptr;
    }

    return reinterpret_cast<const xon::BxonHeader*>(Bytes.data())->GetPayload<T>();
}

bool AssetArchive::Open(const char* Folder, const char* Root, std::string& Error)
{
    m_Root.Set(Root);

    if (!LoadWhole(fnd::TextFormat<kMaxPath>("%s%s", Folder, "info.arc").Get(), m_Info, Error))
    {
        return false;
    }

    m_pParam = GetDocumentPayload<tpArchiveFileParam>(m_Info);

    if (m_pParam == nullptr || !IsParamIntact())
    {
        Error = "info.arc does not hold an intact tpArchiveFileParam";
        m_pParam = nullptr;
        m_Info.clear();

        return false;
    }

    std::string Ignored; // directory.arc is optional

    if (LoadWhole(fnd::TextFormat<kMaxPath>("%s%s", Folder, "directory.arc").Get(), m_Directory, Ignored))
    {
        m_pDirectory = GetDocumentPayload<ArchiveDirectory_maybe>(m_Directory);

        if (m_pDirectory == nullptr)
        {
            m_Directory.clear();
        }
    }

    m_Slots = std::vector<Slot>(m_pParam->m_ArchiveCount);

    for (uint32_t Index = 0; Index < m_pParam->m_ArchiveCount; ++Index)
    {
        const tpArchiveFileParam::Archive& Entry = GetArchive(Index);
        Slot& Archive = m_Slots[Index];

        Archive.m_Path.Format("%s%s", Folder, Entry.m_Name.Get());
        Archive.m_LoadKind = Entry.m_LoadKind;
        Archive.m_OffsetShift = Entry.m_OffsetShift;

        if (Archive.m_LoadKind == ArchiveLoadKind::Whole)
        {
            if (!LoadWhole(Archive.m_Path.Get(), Archive.m_Whole, Error))
            {
                return false;
            }
        }
        else if (Archive.m_LoadKind == ArchiveLoadKind::OnDemand)
        {
            // Like retail, a missing archive is no failure here; reading from it is.
            OpenOnDemand(Archive);
        }
    }

    return true;
}

/**
 * @brief Reads a file into memory and unpacks its zstd frame. 0x1408ED730 (read). The unpacked size is the one the first frame
 * declares, so a second frame would be ignored. Ours keeps to retail's signed 32-bit size but fails where retail would cut it.
 */
bool AssetArchive::LoadWhole(const char* Path, std::vector<uint8_t>& Unpacked, std::string& Error) const
{
    fs::File Input;
    Input.SetRoot(m_Root.Get());

    if (!Input.Open(Path))
    {
        Error = std::string("cannot open ") + Path;
        return false;
    }

    std::vector<uint8_t> Packed(static_cast<size_t>(Input.GetSize()));

    if (Input.Read(Packed.data(), Packed.size()) != Packed.size())
    {
        Error = std::string("cannot read ") + Path;
        return false;
    }

    const uint64_t UnpackedSize = DecompressZstd::GetUnpackedSize(Packed.data(), Packed.size());

    if (UnpackedSize == 0 || UnpackedSize > INT32_MAX)
    {
        Error = std::string("no zstd frame of a usable size in ") + Path;
        return false;
    }

    Unpacked.assign(static_cast<size_t>(UnpackedSize), 0);

    DecompressZstd Stream;
    Stream.Allocate(DecompressZstd::kWorkspaceSize);
    Stream.Begin(Unpacked.data(), Unpacked.size());

    // Retail ignores what Write returns too: a full buffer is the test.
    Stream.Write(Packed.data(), Packed.size());

    if (!Stream.IsComplete())
    {
        Error = std::string("damaged zstd frame in ") + Path;
        Unpacked.clear();

        return false;
    }

    return true;
}

/**
 * @brief Opens an archive and leaves it open for reads. 0x1408ED8F0 (read).
 */
bool AssetArchive::OpenOnDemand(Slot& Archive) const
{
    auto Candidate = std::make_unique<fs::File>();
    Candidate->SetRoot(m_Root.Get());

    if (!Candidate->Open(Archive.m_Path.Get()))
    {
        return false;
    }

    Archive.m_pFile = std::move(Candidate);

    return true;
}

/**
 * @brief Whether everything the index points at lies inside it. Ours.
 */
bool AssetArchive::IsParamIntact(void) const noexcept
{
    const capgras::ByteRange Bytes(m_Info.data(), m_Info.size());

    if (!Bytes.ContainsArray(m_pParam->m_Archives.Get(), m_pParam->m_ArchiveCount) ||
        !Bytes.ContainsArray(m_pParam->m_Files.Get(), m_pParam->m_FileCount))
    {
        return false;
    }

    for (uint32_t Index = 0; Index < m_pParam->m_ArchiveCount; ++Index)
    {
        const tpArchiveFileParam::Archive& Archive = GetArchive(Index);

        if (!Bytes.ContainsText(Archive.m_Name.Get()) || Archive.m_OffsetShift > kMaxOffsetShift)
        {
            return false;
        }
    }

    for (uint32_t Index = 0; Index < m_pParam->m_FileCount; ++Index)
    {
        const tpArchiveFileParam::File& File = GetFile(Index);

        if (!Bytes.ContainsText(File.m_Name.m_Text.Get()) || File.m_Archive >= m_pParam->m_ArchiveCount)
        {
            return false;
        }
    }

    return true;
}

/** @brief The files with that hash; the index is sorted by it. */
static std::span<const tpArchiveFileParam::File> FindAll(const tpArchiveFileParam& Param, uint32_t Hash) noexcept
{
    const tpArchiveFileParam::File* const pBegin = Param.m_Files.Get();
    const tpArchiveFileParam::File* const pEnd = pBegin + Param.m_FileCount;

    const auto IsBefore = [](const tpArchiveFileParam::File& File, uint32_t Wanted) { return File.m_Name.m_Hash < Wanted; };
    const auto IsOther = [Hash](const tpArchiveFileParam::File& File) { return File.m_Name.m_Hash != Hash; };
    const tpArchiveFileParam::File* const pFirst = std::lower_bound(pBegin, pEnd, Hash, IsBefore);

    return { pFirst, std::find_if(pFirst, pEnd, IsOther) };
}

const char* AssetArchive::FindName(uint32_t Hash) const noexcept
{
    const std::span<const tpArchiveFileParam::File> Found = FindAll(*m_pParam, Hash);

    return !Found.empty() ? Found.front().m_Name.m_Text.Get() : nullptr;
}

const tpArchiveFileParam::File* AssetArchive::Find(const fnd::HashTextPtr& Name) const noexcept
{
    for (const tpArchiveFileParam::File& Candidate : FindAll(*m_pParam, Name.GetHash()))
    {
        if (strcmp(Candidate.m_Name.m_Text.Get(), Name.GetText()) == 0)
        {
            return &Candidate;
        }
    }

    return nullptr;
}

bool AssetArchive::ReadFile(const tpArchiveFileParam::File& File, std::vector<uint8_t>& Unpacked, std::string& Error)
{
    return ReadBegin(File, File.GetUnpackedSize(), Unpacked, Error);
}

bool AssetArchive::ReadHeaderPart(const tpArchiveFileParam::File& File, std::vector<uint8_t>& Unpacked, std::string& Error)
{
    return ReadBegin(File, File.m_HeaderPartSize, Unpacked, Error);
}

bool AssetArchive::IsPacked(const tpArchiveFileParam::File& File) const noexcept
{
    return m_Slots[File.m_Archive].m_LoadKind != ArchiveLoadKind::Whole;
}

bool AssetArchive::ReadStored(const tpArchiveFileParam::File& File, size_t PieceSize,
                              const std::function<bool(std::vector<uint8_t>&&)>& TakePiece, std::string& Error)
{
    Slot& Archive = m_Slots[File.m_Archive];

    {
        const std::lock_guard<std::mutex> Guard(m_ReadLock);

        if (Archive.m_pFile == nullptr && Archive.m_LoadKind == ArchiveLoadKind::Streamed)
        {
            OpenOnDemand(Archive);
        }
    }

    if (Archive.m_pFile == nullptr)
    {
        Error = std::string("the archive is not open: ") + Archive.m_Path.Get();
        return false;
    }

    if (File.m_bCompressed == 0)
    {
        Error = "a file stored as it is outside a whole archive: no shipped file is";
        return false;
    }

    const uint64_t Offset = GetFileOffset(File);

    for (uint64_t Done = 0; Done < File.m_StoredSize;)
    {
        std::vector<uint8_t> Piece(static_cast<size_t>(std::min<uint64_t>(PieceSize, File.m_StoredSize - Done)));

        {
            const std::lock_guard<std::mutex> Guard(m_ReadLock);

            if (!Archive.m_pFile->Seek(static_cast<int64_t>(Offset + Done)) ||
                Archive.m_pFile->Read(Piece.data(), Piece.size()) != Piece.size())
            {
                Error = std::string("cannot read from ") + Archive.m_Path.Get();
                return false;
            }
        }

        Done += Piece.size();

        if (!TakePiece(std::move(Piece)))
        {
            break;
        }
    }

    return true;
}

/** @brief Unpacks the first WantedSize bytes of a file, reading no more of the archive than that takes. Ours. */
bool AssetArchive::ReadBegin(const tpArchiveFileParam::File& File, uint64_t WantedSize, std::vector<uint8_t>& Unpacked,
                             std::string& Error)
{
    const Slot& Archive = m_Slots[File.m_Archive];

    if (!IsPacked(File))
    {
        const uint64_t Offset = GetFileOffset(File);

        if (File.m_bCompressed != 0 || File.m_StoredSize != File.GetUnpackedSize() || Offset > Archive.m_Whole.size() ||
            WantedSize > Archive.m_Whole.size() - Offset)
        {
            Error = "the file is not inside its archive";
            return false;
        }

        const uint8_t* Stored = Archive.m_Whole.data() + Offset;
        Unpacked.assign(Stored, Stored + WantedSize);

        return true;
    }

    Unpacked.resize(static_cast<size_t>(WantedSize));

    DecompressZstd Stream;
    Stream.Allocate(DecompressZstd::kWorkspaceSize);
    Stream.Begin(Unpacked.data(), Unpacked.size());

    const auto Unpack = [&Stream](std::vector<uint8_t>&& Piece)
    { return Stream.Write(Piece.data(), Piece.size()) && !Stream.IsComplete(); };

    if (!ReadStored(File, static_cast<size_t>(std::max(WantedSize, kSmallestRead)), Unpack, Error))
    {
        return false;
    }

    if (!Stream.IsComplete())
    {
        Error = "damaged zstd frame";
        return false;
    }

    return true;
}

} // namespace tp::res
