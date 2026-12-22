#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "capgras/ByteRange.h"
#include "libtp/fnd/Hash.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/fnd/Text.h"
#include "libtp/res/Resource.h"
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
        static constexpr uint32_t kDevelopersMask = 3;

        xon::hash_utf8_ptr m_Name;
        uint32_t m_Flags; // 0, or 1 for the shader programs of debug views, most of which were not shipped

        /** @brief Whether the game loads it. The filter that the loader gives its reader, 0x14086B7C0 (read). */
        bool IsWanted(void) const noexcept { return (m_Flags & kDevelopersMask) == 0; }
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

class ResourcePack;

/** @brief Loads PACKs by name. Class name and the two functions are retail's (RTTI, vtable 0x140CEB960). */
class IResourceLoader
{
public:
    virtual fnd::SharedHandle<ResourcePack> Load(const fnd::HashTextPtr& Name) = 0;

    /** @brief The last handle to a pack is gone. */
    virtual void RequestRelease(ResourcePack& Pack) = 0;

protected:
    ~IResourceLoader(void) = default;
};

/**
 * @brief One PACK: its bytes, the resources made from its files and the packs it depends on. The class name, the virtual destructor
 * and the constructor are retail's. Retail's class is also a node of the loader's map, lists and queue (RTTI); ours are
 * containers of the loader.
 */
class ResourcePack
{
public:
    /** @brief Where a pack is on its way. The names are retail's own, from its debug print 0x1407B9770 (read). */
    enum class State : int32_t
    {
        Newborn = 0,
        ReqLoad = 1,
        LoadFile = 2,
        CreateAsset = 3,
        Loaded = 4,
        LoadFailed = 5,
        WaitDepend = 6,
        ReqInit = 7,
        Init = 8,
        Complete = 9,
        Ready = 10,
        ReqRelease = 11,
        Release = 12,
        Destroy = 13,
        ErrorNotFound = 14,
        ErrorNotFoundDependResource = 15,
    };

    /** @brief Another pack this one needs: its name from the import table and, once asked for, the pack. */
    struct Depend
    {
        fnd::HashTextPtr m_Name;
        fnd::SharedHandle<ResourcePack> m_Pack;
    };

    /**
     * @brief Keeps the hash and a copy of the name, cut to 127 characters. 0x1407B8720 (read).
     * @param Loader is told when the last handle goes; null for a pack that nobody shares.
     */
    explicit ResourcePack(const fnd::HashTextPtr& Name, IResourceLoader* Loader = nullptr) noexcept;
    virtual ~ResourcePack(void) = default;

    ResourcePack(const ResourcePack&) = delete;
    ResourcePack& operator=(const ResourcePack&) = delete;

    /**
     * @brief Takes the unpacked bytes, the whole PACK or its header part alone, and checks that everything the tables point at is
     * inside. Ours: retail compares the magic and the version in one go (0x1408EDEA0, read) and trusts the rest.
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

    /**
     * @brief Makes a resource of the asset and of every file whose kind the factory knows, and notes the packs to wait for.
     * 0x1408EDEE0 (read).
     */
    void CreateResources(const ResourceFactory& Factory);

    /** @brief Init and Release of every resource. 0x1407B8BD0 and 0x1407B8AE0 (read). */
    void InitResources(void);
    void ReleaseResources(void);

    /** @brief The resource called Name in this pack, in the packs it depends on, or in theirs; or null. 0x1407B9260 (read). */
    Resource* Find(const fnd::HashTextPtr& Name) const;

    const std::vector<std::unique_ptr<Resource>>& GetResources(void) const noexcept { return m_Resources; }

    /** @brief What the pack is for as a T, once it is ready; null when it is something else. */
    template <typename T>
    const T* GetAsset(void) const noexcept
    {
        return dynamic_cast<const T*>(m_Asset.get());
    }
    std::vector<Depend>& GetDepends(void) noexcept { return m_Depends; }
    const std::vector<Depend>& GetDepends(void) const noexcept { return m_Depends; }

    State GetState(void) const noexcept { return m_State; }
    void SetState(State Value) noexcept { m_State = Value; }

    /** @brief 0x1407B4310 and 0x1407B3F50 (read): neither is true for a pack that failed. */
    bool IsLoading(void) const noexcept { return m_State < State::Ready; }
    bool IsReady(void) const noexcept { return m_State == State::Ready; }

    /** @brief For SharedHandle. */
    void AddHandle(void) noexcept { ++m_HandleCount; }
    void ReleaseHandle(void) noexcept;
    int32_t GetHandleCount(void) const noexcept { return m_HandleCount; }

    /** @brief For a loader that ends: the pack goes now, or with its last handle if somebody still holds one. Ours. */
    static void Abandon(std::unique_ptr<ResourcePack> Pack) noexcept;

private:
    bool IsIntact(std::string& Error) const;
    Resource* FindOwnResource(uint32_t Hash) const noexcept;

    fnd::Text<128> m_Name;
    fnd::HashTextPtr m_Key; // points at m_Name
    std::vector<uint8_t> m_Bytes;
    IResourceLoader* m_pLoader;
    std::atomic<int32_t> m_HandleCount = 0;
    bool m_bIsAbandoned = false; // it belongs to its handles
    std::atomic<State> m_State = State::Newborn;
    std::vector<std::unique_ptr<Resource>> m_Resources;
    std::unique_ptr<Asset> m_Asset;
    std::vector<Depend> m_Depends;
};

/** @brief The state's name as retail prints it. */
const char* GetStateName(ResourcePack::State State) noexcept;

} // namespace tp::res
