#pragma once

#include <cstdint>

#include "libtp/fnd/RelPtr.h"
#include "libtp/xon/Bxon.h"

namespace tp::res
{

/** @brief How an archive is used (docs/formats/archives.md). The names are ours. */
enum class ArchiveLoadKind : uint8_t
{
    Whole = 0,    // read and unpacked in one piece at boot
    OnDemand = 1, // opened at boot, read file by file
    Streamed = 2, // not opened at boot
    None = 0xFF,  // what a slot holds before it is filled
};

/**
 * @brief The payload of info.arc: the archives, and where every file lies in them. The type name and its id are retail's (the BXON
 * header, 0x14086F4C0); the field names are ours.
 */
struct tpArchiveFileParam
{
    static constexpr uint32_t kTypeId = 0x276C7934;
    static constexpr uint32_t kOffsetUnit = 16;

    struct Archive
    {
        fnd::RelPtr<char> m_Name;
        uint32_t m_Unknown04; // 4 in every archive; retail copies it into the archive's slot
        ArchiveLoadKind m_LoadKind;
        uint8_t m_Padding[3];
    };

    struct File
    {
        xon::hash_utf8_ptr m_Name;
        uint32_t m_OffsetInUnits; // in the archive's file, or in its unpacked bytes when it is loaded whole
        uint32_t m_StoredSize;
        uint32_t m_HeaderPartSize;
        uint32_t m_DataPartSize;
        uint8_t m_Archive;
        uint8_t m_bCompressed;
        uint8_t m_Padding[2];

        uint64_t GetOffset(void) const noexcept { return uint64_t{ m_OffsetInUnits } * kOffsetUnit; }
        uint64_t GetUnpackedSize(void) const noexcept { return uint64_t{ m_HeaderPartSize } + m_DataPartSize; }
    };

    uint32_t m_ArchiveCount;
    fnd::RelPtr<Archive> m_Archives;
    uint32_t m_FileCount;
    fnd::RelPtr<File> m_Files; // sorted by hash
};

static_assert(sizeof(tpArchiveFileParam::Archive) == 12);
static_assert(sizeof(tpArchiveFileParam::File) == 28);
static_assert(sizeof(tpArchiveFileParam) == 16);

/** @brief The payload of the optional directory.arc, which does not ship. Its first 8 bytes exist; their meaning is unknown. */
struct ArchiveDirectory_maybe
{
    static constexpr uint32_t kTypeId = 0x1B7BB062; // 0x14086F4A0 (read)

    uint32_t m_Unknown00;
    uint32_t m_Unknown04;
};

} // namespace tp::res
