#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "libtp/gx/MeshLightmap.h"
#include "libtp/gx/SceneFog.h"
#include "libtp/gx/SceneLight.h"
#include "libtp/gx/SceneSpotLight.h"
#include "libtp/math/KMath.h"
#include "libtp/gx/SceneDecal.h"
#include "libtp/rs/SceneBomb.h"
#include "libtp/rs/ShadowCascades.h"

namespace tp::gi
{

struct LightProbes;

} // namespace tp::gi

namespace tp::rs
{

struct GroupLight;
struct SceneSkySphere;

/** @brief tp::gx::SceneDirectionalLight (RTTI; its description is read in 0x1407DE1E0). */
struct SunLight
{
    float m_Color[3] = { 1.0f, 1.0f, 1.0f };              // as a picture stores it
    float m_Intensity = 0.0f;                             // lux; 0: there is none
    K_MATH::CVector m_Direction = { 0.0f, -1.0f, 0.0f }; // the way the light goes
    SunShadowSettings m_Shadows;
    ShadowBlurSettings m_ShadowBlur;
};

/**
 * @brief The light on characters that no lamp gives, and how their eyes catch the light: a part of what the game sets for a frame
 * (tp::fwk::GraphicsSettings +0x4AC, which System gets through its slot 26), with the same layout. The names are those of the constants
 * that they end in.
 */
struct CharacterLight
{
    float m_RimColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    float m_RimIntensity = 0.0f;
    float m_RimPower = 0.0f;
    float m_RimAngleY = 0.0f; // degrees
    float m_RimAngleX = 0.0f;
    float m_ReflectorColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    float m_ReflectorIntensity = 0.0f;
    float m_ReflectorAngleY = 0.0f;
    float m_ReflectorAngleX = 0.0f;
    float m_EyeLightScale = 0.0f;
    float m_EyeLightFadeDistance[2] = {};
    float m_EyeEmissiveCubeScale = 0.0f;
    float m_EyeFixedLightOffset[2] = {};
    float m_EyeSpecularityScale = 0.0f;
    uint8_t m_bEyeFixedLight = 0;
    uint8_t m_Unknown59[3] = {}; // written by the game, not read by System
};

static_assert(offsetof(CharacterLight, m_ReflectorColor) == 32);
static_assert(offsetof(CharacterLight, m_EyeLightScale) == 60);
static_assert(offsetof(CharacterLight, m_bEyeFixedLight) == 88);
static_assert(sizeof(CharacterLight) == 92);

/**
 * @brief What lights a scene, and how bright a picture is made of it. Ours: retail takes the first node of each kind in the scene
 * (0x1408BF260, read). A sky that is null is not there.
 */
struct SceneLights
{
    std::span<const GroupLight> m_Lamps;
    std::span<const gx::SceneSpotLight* const> m_SpotLights; // those with a shadow; they are not among the lamps
    SunLight m_Sun;
    float m_Ev = 0.0f;
    const gx::SceneSkyLight* m_pSky = nullptr;
    const gx::SceneSkyLight* m_pSecondSky = nullptr; // a node whose +0x1B0 is 1; without one the first is used for both
    const gx::SceneLocalSkyLight* m_pLocalSky = nullptr;
    const SceneSkySphere* m_pSkySphere = nullptr; // the picture of the sky
    CharacterLight m_CharacterLight;
    gx::SceneFogs m_Fogs;
    std::span<const SceneBomb> m_BombCylinders; // no light either, but retail has them in the same lists
    std::span<const SceneBomb> m_BombSpheres;
    std::span<const gx::SceneDecal> m_Decals; // and these
    const gx::ILightmapSource* m_pLightmaps = nullptr;
    const gi::LightProbes* m_pLightProbes = nullptr; // for everything without a lightmap; null: no light from there
    float m_GiLightEvaluateScale = 1.0f; // what brings the light between surfaces back to its own size (0x1407EE634, read)
    std::optional<float> m_MeasuredEv; // see SkyAdaptation; without it a sky reflects as bright as it is
};

} // namespace tp::rs
