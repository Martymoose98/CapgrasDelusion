#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "enlighten/GeoGuid.h"
#include "libtp/rhi/Resources.h"

namespace tp::gx
{

/** @brief Where the vertices of a mesh lie in a lightmap: an entry of its level's .uvlmap. The bytes belong to the resource. */
struct MeshLightmap
{
    static constexpr uint32_t kUvStride = 8; // two floats

    Geo::GeoGuid m_Id; // by which the textures are asked for
    std::array<float, 6> m_UvTransform = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
    std::span<const uint32_t> m_ShapeSizes; // how many vertices each shape has
    const uint8_t* m_pUvs = nullptr;        // shape after shape
};

/**
 * @brief Who has the textures of the lightmaps: tp::gi::GiManager, which PassGBuffer asks for every mesh that has one (0x140712C90 in
 * 0x1408A40F0, read). The interface is ours.
 */
class ILightmapSource
{
public:
    virtual ~ILightmapSource(void) = default;

    /** @brief False when there is no light for the mesh yet; then it gets none. */
    virtual bool Find(const Geo::GeoGuid& Mesh, rhi::RefPtr<rhi::TextureView>& Irradiance,
                      rhi::RefPtr<rhi::TextureView>& Direction) const = 0;
};

/** @brief The light that surfaces throw on each other, for the materials of a frame. */
struct IndirectLight
{
    const ILightmapSource* m_pLightmaps = nullptr;
    rhi::RefPtr<rhi::TextureView> m_Black; // for a mesh whose lightmap is not there: "black.bc.rtex"

    // The probes, for all other meshes; "black_volume.rtex" in each when a map has none.
    rhi::RefPtr<rhi::TextureView> m_ProbeIndirection;
    std::array<rhi::RefPtr<rhi::TextureView>, 3> m_ProbeCoefficients;
};

} // namespace tp::gx
