#pragma once

#include <cstddef>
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
    float m_InnerAngle = 0.0f; // radians, across the cone (0x1408B93DC, read)
    float m_OuterAngle = 0.0f;
    uint8_t m_Group = 0;
    bool m_bCastsShadow = false; // then it is a node by itself, not one of a group: 0x1403F4DB0 (read)
    uint32_t m_ShadowMapSize = 0;
    float m_ConstantBias = 0.0f;
    float m_SlopeScaleBias = 0.0f;
    float m_NormalOffsetScale = 0.0f;
    float m_CameraBias = 0.0f;
};

/** @brief A shining rectangle. 0x1403F4670 (read); which length is which is inferred. */
struct RectangleLight
{
    tp::K_MATH::CVector m_Position;
    tp::K_MATH::CQuaternion m_Rotation;
    float m_Color[4] = {};
    float m_Intensity = 0.0f;
    float m_Width = 0.0f;
    float m_Height = 0.0f;
    uint8_t m_Group = 0;
};

/**
 * @brief The lights of the Cavia side, in 16 groups that are switched on and off as a whole. Class name from RTTI, where only its lists
 * have type information (CLightMan::ReserveRectangleLight and its neighbours); the object is at 0x144462780. A level's lights are first kept in
 * those lists; when the level is there, 0x1403F5130 makes one scene node a group of its point and spot lights and one of each rectangle
 * (read). Ours only keeps the lists.
 */
class CLightMan
{
public:
    static constexpr size_t kGroupCount = 16;
    static constexpr size_t kMaxRectanglesInGroup = 128;

    static CLightMan& GetInstance(void);

    /** @brief 0x1403F49B0 and 0x1403F4B20 (read). The colours are cut to 0..1 (0x14003CFA0). */
    void Add(const PointLight& Light);
    void Add(const SpotLight& Light);

    /** @brief 0x1403F4670 (read). */
    void Add(const RectangleLight& Light);

    /** @brief A light that is only seen where it is thrown back: for Enlighten, not for the lighting pass. 0x1403F4840 (read). */
    void AddBounced(const PointLight& Light);

    /**
     * @brief Those that shine only in this frame: a scene's, which come anew with each. 0x1403F4650 and 0x1403F4630 (read), and for those
     * with a shadow 0x1403F6890, which finds the one of the frame before again. They always shine, whatever group they are in.
     */
    void SetSceneLights(std::vector<PointLight> Points, std::vector<SpotLight> Spots);
    const std::vector<PointLight>& GetScenePointLights(void) const noexcept { return m_ScenePointLights; }
    const std::vector<SpotLight>& GetSceneSpotLights(void) const noexcept { return m_SceneSpotLights; }

    /** @brief One bit a group. 0x1403F4440 and 0x1403F58D0 (read). */
    void SetGroupOn(uint8_t Group, bool IsOn) noexcept;

    /** @brief As a map begins: 0x1403F4160 with 1 (read). */
    void SetAllGroupsOn(void) noexcept { m_GroupsOn = kAllGroups; }

    uint16_t GetGroupsOn(void) const noexcept { return m_GroupsOn; }
    bool IsGroupOn(uint8_t Group) const noexcept { return (m_GroupsOn & (1u << Group)) != 0; }

    const std::vector<PointLight>& GetPointLights(void) const noexcept { return m_PointLights; }
    const std::vector<SpotLight>& GetSpotLights(void) const noexcept { return m_SpotLights; }
    const std::vector<RectangleLight>& GetRectangleLights(void) const noexcept { return m_RectangleLights; }
    const std::vector<PointLight>& GetBouncedPointLights(void) const noexcept { return m_BouncedPointLights; }

    /** @brief The part of 0x1403F6F70 that belongs to the lights (inferred: CTitleTask calls it when it ends). */
    void Clear(void) noexcept;

private:
    static constexpr uint16_t kAllGroups = 0xFFFF;

    std::vector<PointLight> m_PointLights;         // ReserveStaticPointLight
    std::vector<SpotLight> m_SpotLights;           // ReserveStaticSpotLight
    std::vector<RectangleLight> m_RectangleLights; // +0x6470, ReserveRectangleLight
    std::vector<PointLight> m_BouncedPointLights;  // ReserveStaticGIPointLight
    std::vector<PointLight> m_ScenePointLights;
    std::vector<SpotLight> m_SceneSpotLights;
    uint16_t m_GroupsOn = 0; // +0x6468
};
