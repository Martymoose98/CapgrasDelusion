#include "wwise/CAkFilePackage.h"

#include <algorithm>
#include <cstring>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"

/** @brief The start of the file. The sizes are those of the four tables that follow it. */
struct PackageHeader
{
    char m_Magic[4]; // "AKPK"
    uint32_t m_HeaderSize; // without the first two fields
    uint32_t m_Version;
    uint32_t m_LanguagesSize;
    uint32_t m_BanksSize;
    uint32_t m_StreamsSize;
    uint32_t m_ExternalsSize;
};

/** @brief A file in a table; its place counts in blocks. */
struct PackageFile
{
    uint32_t m_Id;
    uint32_t m_BlockSize;
    uint32_t m_Size;
    uint32_t m_StartBlock;
    uint32_t m_LanguageId;
};

struct PackageLanguage
{
    uint32_t m_NameOffset; // from the start of the table; UTF-16
    uint32_t m_Id;
};

static constexpr char kPackageMagic[4] = { 'A', 'K', 'P', 'K' };

/** @brief A table's count, then its records; empty when they do not fit. */
template <typename T>
static std::vector<T> CopyRecords(std::span<const uint8_t> Bytes)
{
    uint32_t Count = 0;

    if (Bytes.size() >= sizeof(Count))
    {
        memcpy(&Count, Bytes.data(), sizeof(Count));
    }

    if (Count == 0 || Count > (Bytes.size() - sizeof(Count)) / sizeof(T))
    {
        return {};
    }

    std::vector<T> Records(Count);
    memcpy(Records.data(), Bytes.data() + sizeof(Count), sizeof(T) * Count);

    return Records;
}

bool CAkFilePackage::ReadTable(std::span<const uint8_t> Bytes, std::vector<AkFileEntry>& Entries) const
{
    Entries.clear();

    for (const PackageFile& File : CopyRecords<PackageFile>(Bytes))
    {
        const uint64_t Offset = uint64_t{ File.m_StartBlock } * std::max(File.m_BlockSize, 1u);
        Entries.push_back({ File.m_Id, File.m_LanguageId, Offset, File.m_Size });
    }

    return true;
}

bool CAkFilePackage::Open(const std::string& Path)
{
    m_File.open(Path, std::ios::binary);
    PackageHeader Header = {};
    m_File.read(reinterpret_cast<char*>(&Header), sizeof(Header));

    if (!m_File || memcmp(Header.m_Magic, kPackageMagic, sizeof(kPackageMagic)) != 0)
    {
        capgras::Log("%s: no sound package", Path.c_str());
        return false;
    }

    const uint64_t TablesSize = uint64_t{ Header.m_LanguagesSize } + Header.m_BanksSize + Header.m_StreamsSize + Header.m_ExternalsSize;

    if (TablesSize > Header.m_HeaderSize)
    {
        capgras::Log("%s: its tables do not fit", Path.c_str());
        return false;
    }

    const std::vector<uint8_t> Tables = Read(sizeof(Header), static_cast<size_t>(TablesSize));

    if (Tables.size() != TablesSize)
    {
        capgras::Log("%s: it ends early", Path.c_str());
        return false;
    }

    const std::span<const uint8_t> Bytes(Tables);
    const std::span<const uint8_t> Languages = Bytes.first(Header.m_LanguagesSize);

    for (const PackageLanguage& Language : CopyRecords<PackageLanguage>(Languages))
    {
        std::string Name;

        // The names are plain letters, so one half of each character is enough.
        for (size_t Offset = Language.m_NameOffset; Offset < Languages.size() && Languages[Offset] != 0; Offset += sizeof(char16_t))
        {
            Name += static_cast<char>(Languages[Offset]);
        }

        m_Languages[Language.m_Id] = Name;
    }

    return ReadTable(Bytes.subspan(Header.m_LanguagesSize, Header.m_BanksSize), m_Banks) &&
           ReadTable(Bytes.subspan(size_t{ Header.m_LanguagesSize } + Header.m_BanksSize, Header.m_StreamsSize), m_Streams);
}

bool CAkFilePackage::IsForLanguage(const AkFileEntry& Entry, const std::string& Language) const
{
    const auto Found = m_Languages.find(Entry.m_LanguageId);

    return Found != m_Languages.end() && (Found->second == Language || Found->second == kNoLanguage);
}

const AkFileEntry* CAkFilePackage::FindStream(uint32_t Id, const std::string& Language) const
{
    const auto IsBefore = [](const AkFileEntry& Entry, uint32_t Wanted) { return Entry.m_Id < Wanted; };

    for (auto Entry = std::lower_bound(m_Streams.begin(), m_Streams.end(), Id, IsBefore); Entry != m_Streams.end() && Entry->m_Id == Id;
         ++Entry)
    {
        if (IsForLanguage(*Entry, Language))
        {
            return &*Entry;
        }
    }

    return nullptr;
}

std::vector<uint8_t> CAkFilePackage::Read(uint64_t Offset, size_t Size)
{
    const std::lock_guard Lock(m_Mutex);

    std::vector<uint8_t> Bytes(Size);
    m_File.clear();
    m_File.seekg(static_cast<std::streamoff>(Offset));
    m_File.read(reinterpret_cast<char*>(Bytes.data()), static_cast<std::streamsize>(Size));
    Bytes.resize(static_cast<size_t>(m_File.gcount()));

    return Bytes;
}
