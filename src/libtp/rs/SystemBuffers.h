#pragma once

#include <cstddef>
#include <cstdint>

#include "libtp/math/KMath.h"

namespace tp::rs
{

/** @brief A matrix without its last row, as the shaders take those that only turn, scale and move. */
struct Matrix3x4
{
    float m_Rows[3][4] = { { 1.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f, 0.0f } };

    Matrix3x4(void) = default;
    explicit Matrix3x4(const K_MATH::CMatrix& Source) noexcept;
};

/**
 * @brief The camera and the settings that every shader may read. The names are those the shaders have for them, and so is the layout (their
 * reflection); retail fills it in tp::rs::System::UpdateSystemBuffer, 0x1407EDD40. A matrix is multiplied by a column: its rows lie in the
 * registers (read in the shaders).
 */
struct SystemCbScene
{
    Matrix3x4 m_View;
    K_MATH::CMatrix m_Projection;
    K_MATH::CMatrix m_ViewProjection;
    Matrix3x4 m_InverseView;
    K_MATH::CMatrix m_InverseProjection;
    K_MATH::CMatrix m_InverseViewProjection;
    Matrix3x4 m_PreviousView;
    K_MATH::CMatrix m_PreviousProjection;
    K_MATH::CMatrix m_PreviousViewProjection;
    Matrix3x4 m_PreviousInverseView;
    K_MATH::CMatrix m_PreviousInverseProjection;
    K_MATH::CMatrix m_PreviousInverseViewProjection;
    float m_UvToView[2] = {};
    float m_NearClip = 0.0f;
    float m_FarClip = 0.0f;
    float m_CameraPosition[3] = {};
    float m_CameraFov = 0.0f;
    float m_Time = 0.0f;
    float m_DeltaTime = 0.0f;
    float m_ScreenSize[2] = {};
    float m_FrustumCorner[3] = {};
    float m_ExposureNormalizeFactor = 1.0f;
    float m_LeafDiffuseAlgorithmMix = 0.0f;
    float m_GiLightEvaluateScale = 1.0f;
    float m_EyeLightFadeDistance[2] = {};
    float m_CameraDirection[3] = {};
    float m_EyeAndSkin[21] = {}; // gEyeLightScale to gEyeFixedLightOffsetDirection: settings of characters' eyes and skin; not filled yet
    float m_CameraUp[3] = {};
    float m_Padding37C = 0.0f;
    float m_CameraSide[3] = {};
    float m_EyeSpecularityScale = 0.0f;
};

static_assert(offsetof(SystemCbScene, m_UvToView) == 704);
static_assert(offsetof(SystemCbScene, m_FrustumCorner) == 752);
static_assert(offsetof(SystemCbScene, m_CameraDirection) == 784);
static_assert(offsetof(SystemCbScene, m_CameraUp) == 880);
static_assert(offsetof(SystemCbScene, m_CameraSide) == 896);
static_assert(sizeof(SystemCbScene) == 912);

/** @brief The sun and the sky, as the shaders name and lay them out (their reflection). */
struct SystemCbLight
{
    static constexpr uint32_t kHarmonicCount = 9;

    float m_SunColor[3] = {}; // linear
    float m_SunIntensity = 0.0f; // lux times the exposure
    float m_SunDirection[3] = {}; // the way the light goes
    float m_Padding1C = 0.0f;
    float m_SkyDiffuseIntensity[4] = {};
    float m_SkySpecularIntensity[4] = {};
    float m_GroupLightUvScale[2] = { 1.0f, 1.0f };
    float m_Padding48[2] = {};
    float m_SkyHarmonics[kHarmonicCount][4] = {}; // the sky's soft light by direction
    Matrix3x4 m_SkyTurnBack;
};

static_assert(offsetof(SystemCbLight, m_SkyHarmonics) == 80);
static_assert(offsetof(SystemCbLight, m_SkyTurnBack) == 224);
static_assert(sizeof(SystemCbLight) == 272);

/** @brief The size of the picture, and of the part of it that a frame with fewer pixels fills. By the shaders' reflection. */
struct CbDynamicResolution
{
    float m_DynamicSize[2] = {};
    float m_StaticSize[2] = {};
    float m_Downscale[2] = { 1.0f, 1.0f };
    float m_InverseDownscale[2] = { 1.0f, 1.0f };
};

static_assert(sizeof(CbDynamicResolution) == 32);

} // namespace tp::rs
