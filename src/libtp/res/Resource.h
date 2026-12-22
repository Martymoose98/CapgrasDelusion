#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <span>

#include "libtp/fnd/Hash.h"
#include "libtp/fnd/Text.h"
#include "libtp/res/Asset.h"

namespace tp::res
{

/**
 * @brief One file of a loaded PACK as an object: a texture, a parameter document. Class name and the two pure virtual functions are
 * retail's (RTTI, vtable 0x140ABF8B0); their names are ours, after the pack's states. The bytes belong to the pack.
 */
class Resource
{
public:
    Resource(void) = default;
    virtual ~Resource(void) = default;

    Resource(const Resource&) = delete;
    Resource& operator=(const Resource&) = delete;

    /** @brief Slot 2, on the thread "ResSetup", once every PACK this one depends on is ready. */
    virtual void Init(void) = 0;

    /** @brief Slot 3, before the pack's bytes go away. */
    virtual void Release(void) = 0;

    /** @brief The name, its hash and the header document. 0x1407B3DD0 (read). */
    void SetHeader(const fnd::HashTextPtr& Name, std::span<const uint8_t> Header) noexcept;

    /** @brief The file's bytes in the data part. 0x1407B3E70 (read). */
    void SetData(std::span<const uint8_t> Data) noexcept { m_Data = Data; }

    uint32_t GetHash(void) const noexcept { return m_Hash; }
    const char* GetName(void) const noexcept { return m_Name.Get(); }
    std::span<const uint8_t> GetHeader(void) const noexcept { return m_Header; }
    std::span<const uint8_t> GetData(void) const noexcept { return m_Data; }

private:
    uint32_t m_Hash = 0;
    fnd::Text<64> m_Name;
    std::span<const uint8_t> m_Header;
    std::span<const uint8_t> m_Data;
};

/**
 * @brief Makes the right resource for a file by the last part of its name, "rtex" for "fish.bc.rtex". The class is retail's
 * tp::res::ResourceFactoryImpl (RTTI); registering 0x1407F1330 and making 0x1407F0D50 (read).
 */
class ResourceFactory
{
public:
    using Creator = std::function<std::unique_ptr<Resource>(void)>;

    void Register(const char* Extension, Creator Function);

    /** @brief Null for a file nobody registered; the pack then goes without it, as in retail. */
    std::unique_ptr<Resource> Create(const char* FileName) const;

    /** @brief The asset for a type of document. Retail keeps these in a map of their own (looked up in 0x1408705C0, read). */
    template <typename AssetClass>
    void RegisterAsset(uint32_t TypeId)
    {
        m_AssetCreators[TypeId] = [](void) -> std::unique_ptr<Asset> { return std::make_unique<AssetClass>(); };
    }

    std::unique_ptr<Asset> CreateAsset(uint32_t TypeId) const;

private:
    std::map<uint32_t, Creator> m_Creators; // by the hash of the extension
    std::map<uint32_t, std::function<std::unique_ptr<Asset>(void)>> m_AssetCreators;
};

} // namespace tp::res
