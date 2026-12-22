#pragma once

#include <cstdint>
#include <fstream>
#include <map>
#include <mutex>
#include <span>
#include <string>
#include <vector>

/** @brief One file of a package: a bank or a stream. */
struct AkFileEntry
{
    uint32_t m_Id;
    uint32_t m_LanguageId;
    uint64_t m_Offset;
    uint32_t m_Size;
};

/**
 * @brief A .pck file, Audiokinetic's package of banks and streams (docs/formats/audio_movies_text.md). Class name from RTTI. Files are
 * read when they are asked for; the big packages stay on the disk.
 */
class CAkFilePackage
{
public:
    /** @brief The language of files that are the same in all of them. */
    static constexpr const char* kNoLanguage = "sfx";

    /** @brief Reads the tables. False with a line in the log when the file is missing or no package. */
    bool Open(const std::string& Path);

    const std::vector<AkFileEntry>& GetBanks(void) const noexcept { return m_Banks; }

    /** @brief A stream in the language, or in none; null when there is neither. */
    const AkFileEntry* FindStream(uint32_t Id, const std::string& Language) const;

    /** @brief Whether the file is in that language or in none. */
    bool IsForLanguage(const AkFileEntry& Entry, const std::string& Language) const;

    /** @brief Bytes of the package, from any thread; fewer when it ends early. */
    std::vector<uint8_t> Read(uint64_t Offset, size_t Size);

private:
    bool ReadTable(std::span<const uint8_t> Bytes, std::vector<AkFileEntry>& Entries) const;

    std::ifstream m_File;
    std::mutex m_Mutex;
    std::map<uint32_t, std::string> m_Languages;
    std::vector<AkFileEntry> m_Banks;
    std::vector<AkFileEntry> m_Streams; // by id, as in the file
};
