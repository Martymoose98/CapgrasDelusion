#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "capgras/ByteRange.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/gx/MaterialInstance.h"
#include "libtp/gx/PassProgram.h"
#include "libtp/res/Asset.h"
#include "libtp/xon/Bxon.h"

namespace tp::gx
{

class ResTexture;

/** @brief What a pass asks a material first, five bytes in retail. Read at their uses, 0x1408A0FF0 to 0x1408A1030 and 0x14084DC90. */
struct MaterialFlags
{
    uint8_t m_bCastsShadow;
    uint8_t m_bDistortion;
    uint8_t m_bTwoSided;
    uint8_t m_bWritesDepth; // of a transparent one
    MaterialBlend m_Blend;
};

static_assert(sizeof(MaterialFlags) == 5);

/**
 * @brief A master material ("material/master/master_rs_standard") as the object in its PACK's .xap: everything that a material can set,
 * with its default. The type name is retail's; the fields are read in the methods of tp::gx::AssetMaterialV2 (vtable 0x140CEC5A8).
 */
struct tpGxMaterialV2
{
    static constexpr uint32_t kTypeId = 0x14C0245D;

    /** @brief The pass program for a pass: "gbuffer_pass" and the name of a PACK. */
    struct Program
    {
        xon::hash_utf8_ptr m_Pass;
        xon::hash_utf8_ptr m_Pack;
    };

    /** @brief What the shader wants. The two kinds of integers are treated alike (0x140871520, read). */
    enum class ParameterKind : uint8_t
    {
        Float = 0,
        Integer = 1,
        Integer2_maybe = 2,
    };

    struct Parameter
    {
        xon::hash_utf8_ptr m_Name;
        float m_Default[tpGxMaterialInstanceV2::kFloatsPerParameter];
        uint32_t m_Count;  // of numbers
        uint32_t m_Offset; // in bytes, in the constant buffer
        ParameterKind m_Kind;
        uint8_t m_Padding[3];
    };

    struct ConstantBuffer
    {
        xon::hash_utf8_ptr m_Name;
        uint32_t m_Size;
        uint32_t m_ParameterCount;
        fnd::RelPtr<Parameter> m_Parameters;

        std::span<const Parameter> GetParameters(void) const noexcept { return { m_Parameters.Get(), m_ParameterCount }; }
        const Parameter* Find(uint32_t NameHash) const noexcept;
    };

    uint32_t m_TypeId;
    fnd::RelPtr<char> m_Name; // "rs_standard"
    uint32_t m_ProgramCount;
    fnd::RelPtr<Program> m_Programs;
    uint32_t m_ConstantBufferCount;
    fnd::RelPtr<ConstantBuffer> m_ConstantBuffers;
    uint32_t m_TextureCount;
    fnd::RelPtr<tpGxMaterialInstanceV2::Texture> m_Textures;
    uint32_t m_VariantCount;
    fnd::RelPtr<tpGxMaterialInstanceV2::Variant> m_Variants;
    MaterialFlags m_Flags;
    uint8_t m_Padding[3];

    std::span<const Program> GetPrograms(void) const noexcept { return { m_Programs.Get(), m_ProgramCount }; }
    std::span<const ConstantBuffer> GetConstantBuffers(void) const noexcept { return { m_ConstantBuffers.Get(), m_ConstantBufferCount }; }
    std::span<const tpGxMaterialInstanceV2::Texture> GetTextures(void) const noexcept { return { m_Textures.Get(), m_TextureCount }; }
    std::span<const tpGxMaterialInstanceV2::Variant> GetVariants(void) const noexcept { return { m_Variants.Get(), m_VariantCount }; }

    /** @brief Whether every table and name lies inside Bytes and every parameter inside its buffer. Ours. */
    bool IsIntact(const capgras::ByteRange& Bytes) const noexcept;
};

static_assert(sizeof(tpGxMaterialV2::Program) == 16);
static_assert(sizeof(tpGxMaterialV2::Parameter) == 36);
static_assert(sizeof(tpGxMaterialV2::ConstantBuffer) == 20);
static_assert(offsetof(tpGxMaterialV2, m_Flags) == 0x28);

/** @brief What the renderer asks of a material, be it a master or one made from it. Class name from RTTI (vtable 0x140CEC4B8). */
class IAssetMaterialV2 : public res::Asset
{
public:
    /** @brief The master's own name ("rs_glass"), by which some passes tell materials apart. Slot 6 (read at its use, 0x1408A1060). */
    virtual const char* GetMasterName(void) const noexcept = 0;

    /** @brief Null when the material has nothing for the pass. Slot 9: 0x140870ED0 for a master (inferred from its use, 0x14084D59B). */
    virtual const AssetPassProgram* FindPassProgram(const char* Pass) const = 0;

    /** @brief Slot 22: 0x1408711D0 and 0x140871AC0 (read). */
    virtual MaterialFlags GetFlags(void) const noexcept = 0;

    /** @brief The setting of a switch ("TPUVAR_ENABLE_EMISSIVE_MAP"); false when the material has none. Slot 25: 0x140871150 (read). */
    virtual bool FindVariant(uint32_t NameHash, int32_t& Value) const noexcept = 0;

    /** @brief The constant buffers' names and sizes, which are the master's. */
    virtual std::span<const tpGxMaterialV2::ConstantBuffer> GetConstantBuffers(void) const noexcept = 0;

    /** @brief Writes a constant buffer as the shaders want it. Slot 28: 0x140871520 for a master (read). */
    virtual void FillConstants(size_t Index, uint8_t* Target) const noexcept = 0;

    /** @brief The registers' names, and what goes there; null for a texture that is not there. */
    virtual std::span<const tpGxMaterialInstanceV2::Texture> GetTextureSlots(void) const noexcept = 0;
    virtual const ResTexture* GetTexture(size_t Index) const noexcept = 0;
};

/** @brief A master material. Class name from RTTI. */
class AssetMaterialV2 final : public IAssetMaterialV2
{
public:
    /** @brief 0x140871740 (its place in the vtable; not read). */
    bool Init(const res::ResourcePack& Pack) override;

    const char* GetMasterName(void) const noexcept override { return m_pMaterial->m_Name.Get(); }
    const AssetPassProgram* FindPassProgram(const char* Pass) const override;
    MaterialFlags GetFlags(void) const noexcept override { return m_pMaterial->m_Flags; }
    bool FindVariant(uint32_t NameHash, int32_t& Value) const noexcept override;

    std::span<const tpGxMaterialV2::ConstantBuffer> GetConstantBuffers(void) const noexcept override
    {
        return m_pMaterial->GetConstantBuffers();
    }

    void FillConstants(size_t Index, uint8_t* Target) const noexcept override;
    std::span<const tpGxMaterialInstanceV2::Texture> GetTextureSlots(void) const noexcept override { return m_pMaterial->GetTextures(); }
    const ResTexture* GetTexture(size_t Index) const noexcept override { return m_Textures[Index]; }

private:
    const tpGxMaterialV2* m_pMaterial = nullptr;
    const res::ResourcePack* m_pPack = nullptr;
    std::vector<const ResTexture*> m_Textures;
};

/** @brief A material: what it sets, and its master's defaults for the rest. Class name from RTTI (vtable 0x140CEC6B0). */
class AssetMaterialInstanceV2 final : public IAssetMaterialV2
{
public:
    /** @brief 0x140871C90 (read). */
    bool Init(const res::ResourcePack& Pack) override;

    const char* GetMasterName(void) const noexcept override { return m_pMaster->GetMasterName(); }
    const AssetPassProgram* FindPassProgram(const char* Pass) const override { return m_pMaster->FindPassProgram(Pass); }

    /** @brief The master's, but for those the material overrides. 0x140871AC0 (read). */
    MaterialFlags GetFlags(void) const noexcept override;

    bool FindVariant(uint32_t NameHash, int32_t& Value) const noexcept override;

    std::span<const tpGxMaterialV2::ConstantBuffer> GetConstantBuffers(void) const noexcept override
    {
        return m_pMaster->GetConstantBuffers();
    }

    void FillConstants(size_t Index, uint8_t* Target) const noexcept override;
    std::span<const tpGxMaterialInstanceV2::Texture> GetTextureSlots(void) const noexcept override { return m_pMaster->GetTextureSlots(); }
    const ResTexture* GetTexture(size_t Index) const noexcept override { return m_Textures[Index]; }

private:
    const tpGxMaterialInstanceV2* m_pMaterial = nullptr;
    const AssetMaterialV2* m_pMaster = nullptr;
    std::vector<const ResTexture*> m_Textures;
};

} // namespace tp::gx
