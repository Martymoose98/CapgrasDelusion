#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "capgras/ByteRange.h"
#include "libtp/fnd/Hash.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/Text.h"
#include "libtp/xon/Bxon.h"

namespace tp::res
{

/**
 * @brief The layout of a PACK, version 4 (docs/formats/pack_bxon.md). The names are ours: the format has no type information.
 */
struct PackHeader
{
    /** @brief Another PACK this one needs. */
    struct Import
    {
        xon::hash_utf8_ptr m_Name;
        uint32_t m_Unknown08; // 0 in every PACK
    };

    /** @brief The PACK's public face; every shipped PACK has one, a tpXonAssetHeader. */
    struct Asset
    {
        xon::hash_utf8_ptr m_Name;
        uint32_t m_DocumentSize;
        fnd::RelPtr<uint8_t> m_Document;
        fnd::RelPtr<uint8_t> m_Unknown10; // the bytes "\x05error" in every PACK
    };

    /** @brief The content: a document in the header part and, for some, bytes in the data part. */
    struct File
    {
        static constexpr uint32_t kHasDataBit = 0x80000000;

        xon::hash_utf8_ptr m_Name;
        uint32_t m_DocumentSize;
        fnd::RelPtr<uint8_t> m_Document;
        uint32_t m_DataWord;

        bool HasData(void) const noexcept { return (m_DataWord & kHasDataBit) != 0; }
        uint32_t GetDataOffset(void) const noexcept { return m_DataWord & ~kHasDataBit; }
    };

    static constexpr char kMagic[4] = { 'P', 'A', 'C', 'K' };
    static constexpr uint32_t kVersion = 4;

    char m_Magic[4];
    uint32_t m_Version;
    uint32_t m_TotalSize;
    uint32_t m_HeaderPartSize;
    uint32_t m_DataPartSize;
    uint32_t m_ImportCount;
    fnd::RelPtr<Import> m_Imports;
    uint32_t m_AssetCount;
    fnd::RelPtr<Asset> m_Assets;
    uint32_t m_FileCount;
    fnd::RelPtr<File> m_Files;
};

static_assert(sizeof(PackHeader::Import) == 12);
static_assert(sizeof(PackHeader::Asset) == 20);
static_assert(sizeof(PackHeader::File) == 20);
static_assert(sizeof(PackHeader) == 0x2C);

/**
 * @brief One opened PACK. The class name, the virtual destructor and the constructor are retail's. Retail's class is also a
 * tp::mem::Allocatable, the node of a SharedHandle and of the loader's map, lists and queue (RTTI); those come with the loader.
 */
class ResourcePack
{
public:
    /** @brief Keeps the hash and a copy of the name, cut to 127 characters. 0x1407B8720 (read). */
    explicit ResourcePack(const fnd::HashTextPtr& Name) noexcept;
    virtual ~ResourcePack(void) = default;

    ResourcePack(const ResourcePack&) = delete;
    ResourcePack& operator=(const ResourcePack&) = delete;

    /**
     * @brief Takes the unpacked bytes, the whole PACK or its header part alone, and checks that everything the tables point at is
     * inside. Ours: retail's loader has not been read, and compares no magic anywhere (measured).
     */
    bool Load(std::vector<uint8_t> Unpacked, std::string& Error);

    const fnd::HashTextPtr& GetName(void) const noexcept { return m_Key; }
    const PackHeader& GetHeader(void) const noexcept { return *reinterpret_cast<const PackHeader*>(m_Bytes.data()); }

    std::span<const PackHeader::Import> GetImports(void) const noexcept;
    std::span<const PackHeader::Asset> GetAssets(void) const noexcept;
    std::span<const PackHeader::File> GetFiles(void) const noexcept;

    /** @brief The document as a BXON, or null when it is one of the raw older formats. */
    static const xon::BxonHeader* GetBxon(const uint8_t* Document, uint32_t Size) noexcept;

    /** @brief A file's payload as a T, or null when its document is of another type or too short for one. Ours. */
    template <typename T>
    const T* GetPayload(const PackHeader::File& File) const noexcept
    {
        const xon::BxonHeader* Bxon = GetBxon(File.m_Document.Get(), File.m_DocumentSize);

        return Bxon != nullptr && GetHeaderPart().Contains(Bxon->m_Payload.Get(), sizeof(T)) ? Bxon->GetPayload<T>() : nullptr;
    }

    /** @brief The bytes the header part's pointers may point into. Ours. */
    capgras::ByteRange GetHeaderPart(void) const noexcept { return capgras::ByteRange(m_Bytes.data(), GetHeader().m_HeaderPartSize); }

    /**
     * @brief The bytes a file owns in the data part: up to where the next file's begin. Empty when it has none or when only the
     * header part was loaded.
     */
    std::span<const uint8_t> GetData(const PackHeader::File& File) const noexcept;

private:
    bool IsIntact(std::string& Error) const;

    fnd::Text<128> m_Name;
    fnd::HashTextPtr m_Key; // points at m_Name
    std::vector<uint8_t> m_Bytes;
};

} // namespace tp::res
