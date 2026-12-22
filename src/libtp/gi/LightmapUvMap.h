#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "libtp/gi/AlbedoMap.h"

namespace tp::gi
{

/**
 * @brief A .uvlmap file (class tp::gi::ResEnlightenLightmapUV, vtable 0x140CC2DC0): which meshes a system lights and where the vertices of
 * each lie in the system's lightmap. The names are ours; the fields are read from 0x14071ABB0 unless a comment says otherwise.
 */
struct LightmapUvMap
{
    static constexpr uint32_t kMagic = 0x4D4C5655; // "UVLM"
    static constexpr uint32_t kVersion = 3;        // in all files; retail takes later ones too
    static constexpr int32_t kOwnUvs = -1;

    struct Uv
    {
        float m_U;
        float m_V;
    };

    /** @brief A mesh of the level. */
    struct Instance
    {
        SwappedGuid m_Id;
        uint32_t m_GeometryHash;   // the same as in the system's list of geometry (measured); 0 without UVs
        int32_t m_SharedWith;      // the instance whose UVs it uses too, always one before it (measured), or kOwnUvs
        uint32_t m_VertexCount;
        uint32_t m_FirstVertex;
        uint32_t m_ShapeCount;     // each becomes a vertex buffer; the shapes of the .rmesh (inferred)
        uint32_t m_FirstShape;
        float m_UvTransform[6];    // as Enlighten::SystemDataBlock::UvTransform, and the same values (measured)
        float m_Colour_maybe[4];   // 0.502 grey for most meshes (measured)
    };

    uint32_t m_Magic;
    uint32_t m_Version;
    SwappedGuid m_SystemId;
    uint32_t m_NameHash; // FNV-1 of the name (measured)
    uint32_t m_NameOffset;
    uint32_t m_InstanceCount;
    uint32_t m_InstanceOffset;
    uint32_t m_ShapeCount;
    uint32_t m_ShapeOffset; // u32 each: how many vertices
    uint32_t m_VertexCount;
    uint32_t m_UvOffset;
    uint32_t m_Unknown38[2];

    std::span<const Instance> GetInstances(void) const noexcept { return { At<Instance>(m_InstanceOffset), m_InstanceCount }; }
    std::span<const uint32_t> GetShapes(void) const noexcept { return { At<uint32_t>(m_ShapeOffset), m_ShapeCount }; }
    std::span<const Uv> GetUvs(void) const noexcept { return { At<Uv>(m_UvOffset), m_VertexCount }; }
    const char* GetName(void) const noexcept { return At<char>(m_NameOffset); }

    /** @brief The map at the start of File, or null when it is not one or not whole. Ours: retail compares magic and version only. */
    static const LightmapUvMap* Open(std::span<const uint8_t> File) noexcept;

private:
    template <typename T>
    const T* At(uint32_t Offset) const noexcept
    {
        return reinterpret_cast<const T*>(reinterpret_cast<const uint8_t*>(this) + Offset);
    }
};

static_assert(sizeof(LightmapUvMap) == 64);
static_assert(sizeof(LightmapUvMap::Instance) == 80);

} // namespace tp::gi
