#pragma once

#include <cstddef>
#include <cstdint>

#include "libtp/gx/PassConstants.h"
#include "libtp/math/BoundingBox.h"
#include "libtp/math/KMath.h"
#include "libtp/rhi/CommandList.h"
#include "libtp/rhi/Device.h"

namespace tp::gx
{

/** @brief What a lamp with a shadow map is made from. 0x14084FA60 and 0x1403F4F90 (read). */
struct SpotLightDescription
{
    K_MATH::CVector m_Position;
    K_MATH::CVector m_Direction = { 0.0f, -1.0f, 0.0f }; // of length 1, away from the lamp
    float m_Color[3] = { 1.0f, 1.0f, 1.0f };             // as a picture stores it
    float m_Range = 0.0f;
    float m_Intensity = 0.0f;
    float m_InnerAngle = 0.0f; // radians, across the cone
    float m_OuterAngle = 0.0f;
    float m_ConstantBias = 0.0f;
    float m_SlopeScaleBias = 0.0f;
    float m_NormalOffsetScale = 0.0f;
    float m_CameraBias = 0.0f;
    uint32_t m_MapSize = 1024;

    bool operator==(const SpotLightDescription&) const noexcept = default;
};

/** @brief CbLightPosition, of every lamp that is drawn by itself; names and layout by the shaders' reflection. */
struct CbLightPosition
{
    float m_LocalToWorld[3][4] = {};
    float m_PositionAndRadius[4] = {};
    float m_Attenuation[3] = {}; // 1 / range, its square, 1
    uint32_t m_bEnableSpecular = 1;
};

static_assert(sizeof(CbLightPosition) == 80);

struct CbSpotLight
{
    float m_Direction[4] = {};
    float m_CosineOuter = 0.0f; // of half the angle, as are the others
    float m_InverseCosineRange = 0.0f;
    float m_TangentOuter = 0.0f;
    float m_Padding1C = 0.0f;
};

static_assert(sizeof(CbSpotLight) == 32);

/** @brief CbSpotLightShadow, and at once SystemCbShadowGenerate for what is drawn into the map: retail has one buffer for both. */
struct CbSpotLightShadow
{
    K_MATH::CMatrix m_WorldToMap;
    float m_Direction[3] = {};
    float m_NormalOffsetScale = 0.0f;
    float m_SlopeScaleBias = 0.0f;
    float m_ConstantBias = 0.0f;
    float m_CameraBias = 0.0f;
    float m_ShadowColor = 0.0f; // 0: no light at all in the shadow
};

static_assert(offsetof(CbSpotLightShadow, m_ConstantBias) == 84);
static_assert(sizeof(CbSpotLightShadow) == 96);

/**
 * @brief A lamp that shines into a cone and throws shadows, with its map. Class name from RTTI (vtable 0x140CE9930). Its constants are
 * worked out again only when something of it has changed, as in retail.
 */
class SceneSpotLight
{
public:
    bool Initialize(rhi::Device& Device, const SpotLightDescription& Description);

    /** @brief The same lamp, but it has moved or is brighter now; once a frame at most. Its map stays, and with it the map's size. */
    void Update(const SpotLightDescription& Description) noexcept;

    /** @brief Alone enough for CanReach; Initialize does it too. */
    void SetDescription(const SpotLightDescription& Description) noexcept { m_Description = Description; }

    /** @brief World to the map: the depth is 1 near the lamp and 0 at its range. 0x140850030 (read). */
    static K_MATH::CMatrix MakeShadowMatrix(const SpotLightDescription& Description) noexcept;

    /** @brief 0x14084FDA0 (read). */
    static CbLightPosition MakePositionConstants(const SpotLightDescription& Description) noexcept;
    static CbSpotLight MakeConeConstants(const SpotLightDescription& Description) noexcept;

    /** @brief Whether something in the box can lie in the light, by the ball round it. In 0x1408B5E00 (read). */
    bool CanReach(const K_MATH::BoundingBox& Box) const noexcept;

    const SpotLightDescription& GetDescription(void) const noexcept { return m_Description; }
    const rhi::RefPtr<rhi::ConstantBufferView>& GetPosition(void) const noexcept { return m_Position; }
    const rhi::RefPtr<rhi::ConstantBufferView>& GetColor(void) const noexcept { return m_Color; }
    const rhi::RefPtr<rhi::ConstantBufferView>& GetCone(void) const noexcept { return m_Cone; }
    const rhi::RefPtr<rhi::ConstantBufferView>& GetShadow(void) const noexcept { return m_Shadow; }
    const rhi::RefPtr<rhi::TextureView>& GetMap(void) const noexcept { return m_Map; }
    const rhi::DrawLump& GetMapTarget(void) const noexcept { return *m_MapTarget; }

private:
    struct CbLightColor
    {
        float m_Color[4] = {}; // the fourth, a falloff, no shader reads
    };

    void WriteConstants(void) noexcept;

    SpotLightDescription m_Description;
    PassConstants<CbLightPosition> m_PositionBuffer;
    PassConstants<CbLightColor> m_ColorBuffer;
    PassConstants<CbSpotLight> m_ConeBuffer;
    PassConstants<CbSpotLightShadow> m_ShadowBuffer;
    uint32_t m_Version = 0; // of the buffers, that is written next: the one before may still be in use
    rhi::RefPtr<rhi::ConstantBufferView> m_Position;
    rhi::RefPtr<rhi::ConstantBufferView> m_Color;
    rhi::RefPtr<rhi::ConstantBufferView> m_Cone;
    rhi::RefPtr<rhi::ConstantBufferView> m_Shadow;
    rhi::RefPtr<rhi::TextureView> m_Map;
    rhi::RefPtr<rhi::DrawLump> m_MapTarget; // "shadow_spot_lump"
};

} // namespace tp::gx
