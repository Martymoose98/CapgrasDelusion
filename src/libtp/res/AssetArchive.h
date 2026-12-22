#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "libtp/fnd/Text.h"
#include "libtp/fs/File.h"
#include "libtp/res/ArchiveFileParam.h"

namespace tp::res
{

/**
 * @brief An index (info.arc) and the archives it names. The class name, the virtual destructor and the order of the fields are
 * retail's (RTTI, 0x1408ECAD0, read); there it is also a node of the list its container, tp::res::AssetArchiveContainer, keeps.
 *
 * Differs from retail on purpose: buffers are std::vector instead of an allocator's memory, and every failure is put into words.
 */
class AssetArchive
{
public:
    AssetArchive(void) = default;
    virtual ~AssetArchive(void) = default;

    AssetArchive(const AssetArchive&) = delete;
    AssetArchive& operator=(const AssetArchive&) = delete;

    /**
     * @brief Loads Folder's info.arc, its directory.arc if there is one, and opens every archive by its load kind. 0x1408ED1F0 (read).
     * @param Folder ends in a slash.
     * @param Root goes in front of every path, or null.
     */
    bool Open(const char* Folder, const char* Root, std::string& Error);

    uint32_t GetArchiveCount(void) const noexcept { return m_pParam->m_ArchiveCount; }
    const tpArchiveFileParam::Archive& GetArchive(uint32_t Index) const noexcept { return m_pParam->m_Archives.Get()[Index]; }
    uint32_t GetFileCount(void) const noexcept { return m_pParam->m_FileCount; }
    const tpArchiveFileParam::File& GetFile(uint32_t Index) const noexcept { return m_pParam->m_Files.Get()[Index]; }

    /**
     * @brief The file called Name, or null. 0x1408ECFF0 (read) walks the sorted hashes from the front and compares nothing else;
     * ours searches in halves and compares the name too.
     */
    const tpArchiveFileParam::File* Find(const fnd::HashTextPtr& Name) const noexcept;

    /** @brief The name of the first file with that hash; null when there is none. Ours, for tables that only keep hashes. */
    const char* FindName(uint32_t Hash) const noexcept;

    /** @brief Where a file starts, in the archive's file or in its unpacked bytes. */
    uint64_t GetFileOffset(const tpArchiveFileParam::File& File) const noexcept
    {
        return uint64_t{ File.m_OffsetInUnits } << GetArchive(File.m_Archive).m_OffsetShift;
    }

    /** @brief Whether a file is packed for itself, so that ReadStored can be used. The others lie unpacked in the memory: ReadFile. */
    bool IsPacked(const tpArchiveFileParam::File& File) const noexcept;

    /**
     * @brief Reads what is stored of a packed file, piece by piece, for somebody else to unpack. The part of 0x14086D960 (read) that runs
     * on "ResLoad".
     * @param TakePiece gets each piece; false when it needs no more.
     */
    bool ReadStored(const tpArchiveFileParam::File& File, size_t PieceSize, const std::function<bool(std::vector<uint8_t>&&)>& TakePiece,
                    std::string& Error);

    /** @brief Reads one file and unpacks it: a whole PACK. Several threads may call it at once. */
    bool ReadFile(const tpArchiveFileParam::File& File, std::vector<uint8_t>& Unpacked, std::string& Error);

    /** @brief ReadFile for the PACK's header part alone, which costs no more than reading that much. */
    bool ReadHeaderPart(const tpArchiveFileParam::File& File, std::vector<uint8_t>& Unpacked, std::string& Error);

private:
    /** @brief One archive. Retail's is 304 bytes with the same fields. */
    struct Slot
    {
        fnd::Text<256> m_Path;
        ArchiveLoadKind m_LoadKind = ArchiveLoadKind::None;
        uint32_t m_OffsetShift = 0;
        std::vector<uint8_t> m_Whole;
        std::unique_ptr<fs::File> m_pFile;
    };

    bool LoadWhole(const char* Path, std::vector<uint8_t>& Unpacked, std::string& Error) const;
    bool OpenOnDemand(Slot& Archive) const;
    bool ReadBegin(const tpArchiveFileParam::File& File, uint64_t WantedSize, std::vector<uint8_t>& Unpacked, std::string& Error);
    bool IsParamIntact(void) const noexcept;

    fnd::Text<64> m_Root;
    std::vector<Slot> m_Slots;
    std::vector<uint8_t> m_Info;
    const tpArchiveFileParam* m_pParam = nullptr;
    std::vector<uint8_t> m_Directory;
    const ArchiveDirectory_maybe* m_pDirectory = nullptr;
    std::mutex m_ReadLock; // ours: a seek and its read belong together
};

} // namespace tp::res
