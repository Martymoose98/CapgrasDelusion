#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "capgras/ByteRange.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/xon/Bxon.h"

namespace tp::gx
{

/**
 * @brief How a material goes over what is behind it. 0x1408A1020 and 0x1408A1030 (read): below 2 it is in the G-buffer, from 2 on in
 * the transparent pass. That 1 tests the alpha is measured: 1,046 of 1,160 such materials have a threshold, one of 4,610 others.
 */
enum class MaterialBlend : uint8_t
{
    Opaque = 0,
    AlphaTest = 1,
    Transparent_maybe = 2, // 3, 4 and 5 exist too
};

/**
 * @brief A material as the object in a material PACK's .xap: a master material and what this one sets of it. The type name and its
 * id are retail's (0x140039F00); which field is which is read in tp::gx::AssetMaterialInstanceV2's initialisation, 0x140871C90.
 */
struct tpGxMaterialInstanceV2
{
    static constexpr uint32_t kTypeId = 0x3ABE8760;
    static constexpr size_t kFloatsPerParameter = 4;

    /** @brief A value of a constant buffer, found by its name. Retail turns the floats into integers where the shader wants those. */
    struct Parameter
    {
        xon::hash_utf8_ptr m_Name;
        float m_Value[kFloatsPerParameter];
        uint8_t m_Unknown18[12];
    };

    struct ConstantBuffer
    {
        xon::hash_utf8_ptr m_Name;
        uint32_t m_Unknown08;
        uint32_t m_ParameterCount;
        fnd::RelPtr<Parameter> m_Parameters;

        std::span<const Parameter> GetParameters(void) const noexcept { return { m_Parameters.Get(), m_ParameterCount }; }
    };

    /** @brief A texture register of the shaders ("texBaseColor") and the file that goes there. */
    struct Texture
    {
        xon::hash_utf8_ptr m_Register;
        xon::hash_utf8_ptr m_File;
        uint8_t m_Unknown10[4];
    };

    /** @brief A switch of the master material ("TPUVAR_ENABLE_EMISSIVE_MAP"), which chooses among its compiled shaders. */
    struct Variant
    {
        xon::hash_utf8_ptr m_Name;
        uint32_t m_Value;
        uint32_t m_Unknown0C;
        uint32_t m_Unknown10;
    };

    /** @brief One of the master's flags, and whether this material has a value of its own for it. 0x140871AC0 (read). */
    template <typename T>
    struct Override
    {
        uint8_t m_bIsSet;
        T m_Value;
    };

    uint32_t m_TypeId;
    xon::hash_utf8_ptr m_Master;
    uint32_t m_ConstantBufferCount;
    fnd::RelPtr<ConstantBuffer> m_ConstantBuffers;
    uint32_t m_TextureCount;
    fnd::RelPtr<Texture> m_Textures;
    uint32_t m_VariantCount;
    fnd::RelPtr<Variant> m_Variants;
    Override<uint8_t> m_CastsShadow;
    Override<uint8_t> m_Distortion;
    Override<uint8_t> m_TwoSided;
    Override<uint8_t> m_WritesDepth;
    Override<MaterialBlend> m_BlendMode;
    uint8_t m_Padding[2];

    std::span<const ConstantBuffer> GetConstantBuffers(void) const noexcept { return { m_ConstantBuffers.Get(), m_ConstantBufferCount }; }

    /** @brief The file for a texture register, or null. Ours; needs a document that IsIntact. */
    const Texture* FindTexture(const char* Register) const noexcept;

    /** @brief The four floats of a parameter of any constant buffer, or null. Ours; needs a document that IsIntact. */
    const float* FindParameter(const char* Name) const noexcept;

    /** @brief Whether every table and name lies inside Bytes. Ours. */
    bool IsIntact(const capgras::ByteRange& Bytes) const noexcept;
};

static_assert(sizeof(tpGxMaterialInstanceV2::Parameter) == 36);
static_assert(sizeof(tpGxMaterialInstanceV2::ConstantBuffer) == 20);
static_assert(sizeof(tpGxMaterialInstanceV2::Texture) == 20);
static_assert(sizeof(tpGxMaterialInstanceV2::Variant) == 20);
static_assert(offsetof(tpGxMaterialInstanceV2, m_BlendMode) == 0x2C);
static_assert(sizeof(tpGxMaterialInstanceV2) == 0x30);

} // namespace tp::gx
