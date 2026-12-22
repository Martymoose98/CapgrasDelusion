#pragma once

#include <cstdint>
#include <span>

#include "libtp/math/Frustum.h"
#include "libtp/math/KMath.h"

namespace tp::gx
{

/** @brief Who looks at the scene: a bit for each in the masks of a node, of a part and of a place. Read where they are used; the names are ours. */
struct SceneView
{
    static constexpr uint32_t kCamera = 0;
    static constexpr uint32_t kFirstCascade = 1; // 0x1408B58B0; the other cascades follow
    static constexpr uint32_t kSpotLamp = 6;     // 0x1408B5E00

    /** @brief A mesh at many places has lists for the camera and three cascades, and for nobody else (0x14061CA20). */
    static constexpr uint32_t kInstancedCount = 4;
};

/** @brief How detailed the player wants the scene. GxCentral keeps it (0x1407D0460, 0x1407D0470); 0x1403B3DC0 sets it (read). */
struct LodOption
{
    bool m_bEnabled = true; // without it everything is drawn at its first level
    float m_Scale = 1.0f;   // of every size on the screen: 1, 0.8 or 0.5
};

/**
 * @brief The view of the camera or of a shadow map, for leaving out what it does not see. A shadow map has the camera's matrices with its
 * own planes, so a mesh that is too small for the camera has no shadow either. 0x140879AE0 and 0x1408B58B0 (read).
 */
struct CullView
{
    uint32_t m_Index = SceneView::kCamera;
    K_MATH::CMatrix m_View;
    K_MATH::CMatrix m_Projection;
    K_MATH::Frustum m_Frustum; // in the space of the camera
    LodOption m_Lod;

    /**
     * @brief The distance at which a sphere is as large on the screen as Size says. In 0x1407D5C30, 0x140868010 and 0x1407D9D90 (read);
     * the formula is in docs/formats/meshes_materials.md.
     */
    float GetDistance(float Radius, float Size) const noexcept;

    /** @brief Whether a box is large enough and not outside. Both boxes are in the space of the camera. In 0x1407D5C30 (read). */
    bool CanSee(const K_MATH::OrientedBox& Box, float LeastSize) const noexcept;

    /** @brief The level of detail for a box, by the sizes of all levels. 0x1407D5200, and 0x140868EB0 for one place of many (read). */
    uint32_t SelectLevel(const K_MATH::OrientedBox& Box, std::span<const float> LevelSizes) const noexcept;
};

/** @brief What a camera sees. */
CullView MakeCameraCullView(const K_MATH::CMatrix& View, const K_MATH::CMatrix& Projection, const LodOption& Lod) noexcept;

/** @brief What a map of the sun's shadows covers; Camera is what MakeCameraCullView made. In 0x1408B58B0 (read). */
CullView MakeCascadeCullView(const CullView& Camera, const K_MATH::CMatrix& WorldToMap, uint32_t Cascade) noexcept;

} // namespace tp::gx
