#pragma once

#include <cstdint>
#include <vector>

#include "libtp/math/KMath.h"

/** @brief A light that shines in all directions, up to a range. */
struct PointLight
{
    tp::K_MATH::CVector m_Position;
    float m_Color[4] = {}; // each 0 to 1
    float m_Range = 0.0f;
    float m_Intensity = 0.0f; // the unit is not known: the lighting shader decides it
    uint8_t m_Group = 0;
};

/** @brief A light that shines into a cone. */
struct SpotLight
{
    tp::K_MATH::CVector m_Position;
    tp::K_MATH::CVector m_Direction; // of length 1, away from the light
    float m_Color[4] = {};
    float m_Range = 0.0f;
    float m_Intensity = 0.0f;
    float m_InnerAngle = 0.0f; // radians; from the axis or across the cone is not settled
    float m_OuterAngle = 0.0f;
    uint8_t m_Group = 0;
};

/**
 * @brief The lights of the Cavia side, in 16 groups that are switched on and off as a whole. The object is at 0x144462780 and has no type
 * information, so the name is ours. Retail hands each group to the renderer as one scene node; ours only keeps the list.
 */
class LightManager
{
public:
    static LightManager& GetInstance(void);

    /** @brief 0x1403F49B0 and 0x1403F4B20 (read). The colours are cut to 0..1 (0x14003CFA0). */
    void Add(const PointLight& Light);
    void Add(const SpotLight& Light);

    /** @brief One bit a group. 0x1403F4440 and 0x1403F58D0 (read). */
    void SetGroupOn(uint8_t Group, bool IsOn) noexcept;
    bool IsGroupOn(uint8_t Group) const noexcept { return (m_GroupsOn & (1u << Group)) != 0; }

    const std::vector<PointLight>& GetPointLights(void) const noexcept { return m_PointLights; }
    const std::vector<SpotLight>& GetSpotLights(void) const noexcept { return m_SpotLights; }

    /** @brief The part of 0x1403F6F70 that belongs to the lights (inferred: CTitleTask calls it when it ends). */
    void Clear(void) noexcept;

private:
    std::vector<PointLight> m_PointLights;
    std::vector<SpotLight> m_SpotLights;
    uint16_t m_GroupsOn = 0; // +0x6468
};
