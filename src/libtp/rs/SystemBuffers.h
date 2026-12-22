#pragma once

#include <cstddef>
#include <cstdint>

#include "libtp/gx/SceneLight.h"
#include "libtp/math/KMath.h"
#include "libtp/rs/SceneLights.h"

/**
 * @brief The constants of a frame that System hands to its passes and materials. The names and the layouts of the buffers are those of the
 * shaders (their reflection); what goes into them is read in retail's tp::rs::System::SceneTraverse, 0x1407E8710, and UpdateSystemBuffer,
 * 0x1407EDD40, unless it says otherwise. The functions are ours: retail does all of it inside those two.
 */
namespace tp::rs
{

/** @brief A matrix without its last row, as the shaders take those that only turn, scale and move. */
struct Matrix3x4
{
    float m_Rows[3][4] = { { 1.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f, 0.0f } };

    Matrix3x4(void) = default;
    explicit Matrix3x4(const K_MATH::CMatrix& Source) noexcept;

    /** @brief With the last row again. */
    K_MATH::CMatrix Expand(void) const noexcept;
};

/**
 * @brief The camera and the settings that every shader may read. A matrix is multiplied by a column: its rows lie in the registers (read in
 * the shaders). The numbers that are written here are retail's own: variables that nothing in it changes (0x14130E4F8 to 0x14130E560).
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
    float m_UvToView[2] = {}; // from the middle of the picture to its edge, on the far plane
    float m_NearClip = 0.0f;
    float m_FarClip = 0.0f;
    float m_CameraPosition[3] = {};
    float m_CameraFov = 0.0f; // from the lower edge to the upper one, radians
    float m_Time = 0.0f;
    float m_DeltaTime = 0.0f;
    float m_ScreenSize[2] = {};
    float m_FrustumCorner[3] = {};
    float m_ExposureNormalizeFactor = 1.0f;
    float m_LeafDiffuseAlgorithmMix = 0.5f;
    float m_GiLightEvaluateScale = 1.0f; // of two numbers of tp::gi::GiManager; 1 without it (0x140712BF0, 0x140712C70)
    float m_EyeLightFadeDistance[2] = {};
    float m_CameraDirection[3] = {}; // towards the viewer: the camera's z axis, and it looks along -z
    float m_EyeLightScale = 0.0f;
    float m_SkinDualLobeSpecularMix = 0.15f;
    float m_EyeSpecularityForIbl = 0.05f;
    float m_ScleraRoughnessMix = 1.0f;
    float m_ScleraRoughness = 0.1f;
    float m_ScleraLightScale = 1.0f;
    float m_IrisCausticsLightDirection[3] = {}; // away from the viewer and down, by half a right angle
    float m_IlluminanceEmissiveInfluence = 1.0f;
    float m_EyeEmissiveCubeScale = 0.0f;
    float m_IrisCausticsRatio = 0.5f;
    int32_t m_IrisCausticsOverride = 0;
    float m_IrisConcavityScale = 10.0f;
    float m_IrisConcavityPower = 1.0f;
    float m_Padding358[2] = {};
    float m_EyeFixedLightOffsetDirection[4] = {}; // the last one switches it on
    float m_CameraUp[3] = {};
    float m_Padding37C = 0.0f;
    float m_CameraSide[3] = {};
    float m_EyeSpecularityScale = 0.0f;

    /**
     * @brief Everything that follows from the camera. What was there becomes the last frame's; the first time both are the same. Retail has
     * the last frame's from the camera itself.
     */
    void SetCamera(const K_MATH::CMatrix& View, const K_MATH::CMatrix& Projection, float Near, float Far, bool IsFirst) noexcept;
    void SetCharacterLight(const CharacterLight& Light) noexcept;
};

static_assert(offsetof(SystemCbScene, m_UvToView) == 704);
static_assert(offsetof(SystemCbScene, m_FrustumCorner) == 752);
static_assert(offsetof(SystemCbScene, m_CameraDirection) == 784);
static_assert(offsetof(SystemCbScene, m_IrisCausticsLightDirection) == 820);
static_assert(offsetof(SystemCbScene, m_IrisConcavityPower) == 852);
static_assert(offsetof(SystemCbScene, m_EyeFixedLightOffsetDirection) == 864);
static_assert(offsetof(SystemCbScene, m_CameraUp) == 880);
static_assert(offsetof(SystemCbScene, m_CameraSide) == 896);
static_assert(offsetof(SystemCbScene, m_EyeSpecularityScale) == 908);
static_assert(sizeof(SystemCbScene) == 912);

/** @brief A colour or a direction with the register's fourth number, which no shader reads unless it is named. */
struct Float3Padded
{
    float m_X = 0.0f;
    float m_Y = 0.0f;
    float m_Z = 0.0f;
    float m_Padding = 0.0f;
};

/** @brief The sun and the sky. Without one of them, the numbers it starts with stay (read). */
struct SystemCbLight
{
    float m_SunColor[3] = { 1.0f, 1.0f, 1.0f };      // linear
    float m_SunIntensity = 0.0f;                     // lux times the exposure
    float m_SunDirection[3] = { 0.0f, -1.0f, 0.0f }; // the way the light goes
    float m_Padding1C = 0.0f;
    float m_SkyDiffuseIntensity[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    float m_SkySpecularIntensity[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    float m_GroupLightUvScale[2] = { 1.0f, 1.0f }; // given to System when it starts; 1 is inferred. Only for texGroupLight, which is off
    float m_Padding48[2] = {};
    Float3Padded m_SkyHarmonics[gx::SceneSkyLight::kHarmonicCount]; // the sky's soft light by direction
    Matrix3x4 m_SkyTurnBack;
};

static_assert(offsetof(SystemCbLight, m_SkyDiffuseIntensity) == 32);
static_assert(offsetof(SystemCbLight, m_GroupLightUvScale) == 64);
static_assert(offsetof(SystemCbLight, m_SkyHarmonics) == 80);
static_assert(offsetof(SystemCbLight, m_SkyTurnBack) == 224);
static_assert(sizeof(SystemCbLight) == 272);

/** @brief The sky that is reflected in one box of the scene. All 0 without one; retail leaves the matrix as it finds it then. */
struct SystemCbLocalIbl
{
    float m_BoxTransformInverse[3][4] = {};
    float m_BoxHalfExtent[3] = {};
    uint32_t m_bParallaxCorrect = 0;
    Float3Padded m_CameraOffset;
    float m_Intensity[3] = {};
    uint32_t m_Count = 0; // 0 or 1
};

static_assert(offsetof(SystemCbLocalIbl, m_CameraOffset) == 64);
static_assert(sizeof(SystemCbLocalIbl) == 96);

/** @brief The light round the edge of characters, and a second one from another side, as four numbers for each colour. */
struct SystemCbRimLight
{
    float m_RimLightColor[3] = {};
    float m_RimLightPower = 0.0f;
    Float3Padded m_RimLightDirection;
    float m_ReflectorHarmonics[4][4] = {}; // red, green, blue and a 1 for each
};

static_assert(offsetof(SystemCbRimLight, m_ReflectorHarmonics) == 32);
static_assert(sizeof(SystemCbRimLight) == 96);

/**
 * @brief Where the light probes of a map lie in their textures. What it starts with is what retail has before a map brings probes
 * (0x140719FB0, read); 0x14071CD10 copies the probes' own numbers over it.
 */
struct SystemCbLightProbe
{
    Float3Padded m_IndirectionClipmapScale = { 1.0f, 1.0f, 1.0f };
    Float3Padded m_IndirectionClipmapOrigin;
    float m_IndirectionTextureSize[3] = {};
    int32_t m_LodMin = 0;
    float m_AtlasBlockScale[3] = {};
    float m_LodDistance = 1.0f;
};

static_assert(offsetof(SystemCbLightProbe, m_AtlasBlockScale) == 48);
static_assert(sizeof(SystemCbLightProbe) == 64);

/** @brief A part of the frame's targets, from the upper left corner on. */
struct RenderSize
{
    uint32_t m_Width = 0;
    uint32_t m_Height = 0;
};

/** @brief How much of the targets the frame fills. */
struct CbDynamicResolution
{
    float m_DynamicSize[2] = {};
    float m_StaticSize[2] = {};
    float m_Downscale[2] = { 1.0f, 1.0f };
    float m_InverseDownscale[2] = { 1.0f, 1.0f }; // retail writes the one for the width into both

    /** @brief 0x140897170 (read): whole pixels, and the scale that they are of the whole. */
    static CbDynamicResolution Make(uint32_t Width, uint32_t Height, float Scale) noexcept;

    RenderSize GetSize(void) const noexcept { return { static_cast<uint32_t>(m_DynamicSize[0]), static_cast<uint32_t>(m_DynamicSize[1]) }; }
};

static_assert(sizeof(CbDynamicResolution) == 32);

/**
 * @brief Keeps what a sky reflects in step with the scene. A sky may name the exposure that belongs to its picture; its reflection is then
 * made brighter or darker by as much as the brightness of what the camera sees is away from that, and follows it slowly.
 */
class SkyAdaptation
{
public:
    /**
     * @param MeasuredEv what the mean brightness of the last pictures asks for (System +0x5144)
     * @param IsCut the picture has nothing to do with the last one (System +0x14271; inferred): it follows at once
     * @return the factor for the sky's reflection
     */
    float Update(const gx::SceneSkyLight* Sky, float MeasuredEv, float DeltaSeconds, bool IsCut) noexcept;

private:
    float m_ReferenceEv = 0.0f; // System +0x5158
    float m_Ev = 0.0f;          // System +0x515C
};

/** @param Ev the exposure of the frame. A sun without intensity is what retail has without one; the sky may be null. */
SystemCbLight MakeLightConstants(const SunLight& Sun, const gx::SceneSkyLight* Sky, float Ev, float SkyFactor) noexcept;
SystemCbLocalIbl MakeLocalIblConstants(const gx::SceneLocalSkyLight* Light, float Ev) noexcept;
SystemCbRimLight MakeRimLightConstants(const CharacterLight& Light) noexcept;

} // namespace tp::rs
