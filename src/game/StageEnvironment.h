#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

#include "game/StageFogs.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/PfxSettings.h"
#include "libtp/math/KMath.h"
#include "libtp/math/KeyCurve.h"
#include "libtp/rs/SceneLights.h"

/** @brief The stages in the order of the executable's table of names, 0x1413060E0 (read). There are 76; only those that code asks for. */
enum class StageId : uint32_t
{
    None = 0,  // "None": what a map without surroundings gets
    Title = 1, // "TITLE"
};

/** @brief The name as the files of the stages have it: in capitals. The scenes' are as the scripts write them. */
std::string MakeStageName(const char* MapName);

/** @brief The stage with a map's name in capitals, or None. 0x140366D40 and 0x1400713C0 (read). */
StageId FindStageOfMap(const char* MapName);

/** @brief The sun of a stage. */
struct StageSun
{
    float m_Color[4];
    float m_Intensity; // lux
    float m_Zenith;    // degrees between straight up and the sun
    float m_Azimuth;   // degrees round the vertical
};

static_assert(sizeof(StageSun) == 28);

/**
 * @brief The light that surfaces throw on each other (0x140362D60 and 0x140081BE0, read): how much of each kind of light goes into it, and
 * its own sky, which is one colour and has nothing to do with the sky that is seen.
 */
struct StageBouncedLight
{
    float m_Strength; // of all of it, in the picture
    float m_Sun;
    float m_SpotLights;
    float m_PointLights;
    float m_RectangleLights;
    float m_SkyColor[4];
    float m_SkyIntensity;
    float m_ProbeDistance; // from the camera to the middle of the probes' grids, along the z axis of its view
    uint8_t m_bSky;
    uint8_t m_Filler2D[3];
};

static_assert(offsetof(StageBouncedLight, m_SkyIntensity) == 36);
static_assert(sizeof(StageBouncedLight) == 48);

/** @brief The light of a sky: a PACK with its picture, and how bright it is. */
struct StageSkyLight
{
    float m_DiffuseIntensity;
    float m_SpecularIntensity;
    float m_ReferenceEv;               // see tp::rs::SkyAdaptation
    tp::xon::hash_utf8_ptr m_PackName; // "bg/skylight/..."
    uint8_t m_bHasReferenceEv;
    uint8_t m_Filler15[3];
};

static_assert(sizeof(StageSkyLight) == 24);

/**
 * @brief What lit particles are shown in (0x1403F63B0 and 0x1403F70E0, read): a colour from everywhere and two lights from the sides, which
 * no shadow takes away, and the stage's sun with its shadow.
 */
struct StageParticleLight
{
    static constexpr uint32_t kSideCount = 2;

    struct Side
    {
        float m_AngleY; // degrees
        float m_AngleX;
        float m_Color[4];
        float m_Intensity;
    };

    float m_AmbientColor[4];
    float m_AmbientIntensity;
    Side m_Sides[kSideCount];
    float m_SunShare;       // of the sun's own strength
    uint8_t m_bHasOwnLight; // else all but the sun is the sun's colour with the strength of the sky's reflections; 61 of 76 stages have it
    uint8_t m_Filler51[3];
};

static_assert(offsetof(StageParticleLight, m_SunShare) == 76);
static_assert(sizeof(StageParticleLight) == 84);

/** @brief The picture of the sky on its dome. */
struct StageSky
{
    tp::xon::hash_utf8_ptr m_PackName; // "bg/skytexture/..."; without one it is the renderer's default
    float m_Unknown8[3];               // kept with the others, but nobody asks for it; 0 in the stages looked at
    tp::K_MATH::CVector m_Scale;
    tp::K_MATH::CVector m_Angles; // radians; about y first, then x, then z
    float m_MultipliedColor[4];
    float m_MultipliedBrightness;
    float m_AddedColor[4];
    float m_AddedBrightness;
};

static_assert(sizeof(StageSky) == 84);

/** @brief How bright the picture of a stage is taken (0x14035A120, read). */
struct StageExposure
{
    float m_LeastEv;
    float m_GreatestEv;
    float m_Compensation; // taken off what the picture asks for: more is brighter
    float m_Speed;        // how much of the way is done in a second, as the power of e
    uint8_t m_bIsAutomatic;
    uint8_t m_Filler11[3];
    uint32_t m_CurveIndex; // in exposure_offset_curve_setting.bxon; 0 in every stage and area, and that curve is empty (measured)
    float m_Measure[6];    // how the picture is measured: tp::gx::LuminanceMeasure without its switch
};

static_assert(offsetof(StageExposure, m_bIsAutomatic) == 16);
static_assert(sizeof(StageExposure) == 48);

/** @brief A colour that grows across the finished picture; see tp::gx::ScreenGradientSetting, which it becomes. */
struct StageGradient
{
    float m_Angle; // radians
    float m_Offset;
    float m_BandRange;
    float m_Exponent;
    float m_Color[4];
    uint8_t m_bEnabled;
    uint8_t m_bShines;
    uint8_t m_Filler22[2];
};

static_assert(sizeof(StageGradient) == 36);

/** @brief A record of gradation_map_setting.bxon: a picture whose colours take the place of the brightnesses. */
struct GradationMapRecord
{
    tp::gx::GradationMapSetting m_Setting;
    tp::xon::hash_utf8_ptr m_PackName;
};

static_assert(sizeof(GradationMapRecord) == 28);

/** @brief A record of color_grading_setting.bxon: curves from the light that comes in to the light that goes out, both from 0 to 1. */
struct ColorGradingPreset
{
    static constexpr uint32_t kColorCount = 3;

    float m_MaxRange;              // see tp::gx::ColorGradingSetting
    float m_MasterEnds[2];         // 0 and 1 in every record; what follows is the same for the colours
    tp::K_MATH::KeyCurve m_Master; // for all three colours, before their own; without points it changes nothing
    float m_ColorEnds[2];
    tp::K_MATH::KeyCurve m_Colors[kColorCount];
};

static_assert(offsetof(ColorGradingPreset, m_Master) == 12);
static_assert(offsetof(ColorGradingPreset, m_Colors) == 32);
static_assert(sizeof(ColorGradingPreset) == 68);

/** @brief The shadows of the sun (0x1403617D0 and 0x1407EDD40, read). */
struct StageShadows
{
    static constexpr uint32_t kCascades = tp::rs::kMaxCascades;

    float m_Color[4];
    float m_ConstantBias[kCascades];
    float m_SlopeScaleBias;
    float m_SplitRatio;
    float m_NormalOffsetScale;
    float m_Splits[kCascades]; // metres; for the split mode in which they are given
    float m_BlurSharpness;
    float m_BlendBand;
    float m_CameraBias[kCascades];
    uint8_t m_LastCascade; // the number of cascades less one
    uint8_t m_SplitMode;
    uint8_t m_bIsSmooth;
    uint8_t m_Filler57;
    float m_FadeStart; // metres from the camera
    float m_FadeEnd;
};

static_assert(offsetof(StageShadows, m_LastCascade) == 84);
static_assert(sizeof(StageShadows) == 96);

/**
 * @brief The surroundings of a stage: a record of stage_base_environment.bxon, whose type is BaseEnvironmentSettings. The fields are named
 * after what 0x140362D60, 0x14035A120 and 0x1403617D0 do with them (read); the rest is not taken apart (docs/title_scene.md).
 */
struct StageEnvironmentRecord
{
    uint32_t m_Unknown0;
    StageSun m_Sun;
    StageSkyLight m_SkyLight;
    StageSkyLight m_SecondSkyLight;
    uint8_t m_Unknown50[8];
    StageBouncedLight m_BouncedLight;
    tp::rs::CharacterLight m_CharacterLight;
    float m_ManualEv; // for an exposure that is not automatic
    float m_NearClip;
    float m_FarClip;
    tp::gx::ColorFilterSetting m_ColorFilter;
    uint32_t m_ColorGradingIndex;
    uint32_t m_SsaoIndex;
    uint32_t m_BloomIndex;
    tp::gx::DofSetting m_Dof;
    StageExposure m_Exposure;
    uint32_t m_DisplayMapIndex;
    uint32_t m_GradationMapIndex;
    StageGradient m_Gradient;
    uint32_t m_LightStreakIndex;
    uint32_t m_LightShaftIndex;
    tp::gx::SsrSetting m_Reflections;
    tp::gx::HeatShimmerSetting m_HeatShimmer;
    StageShadows m_Shadows;
    StageFogs m_Fogs;
    uint8_t m_Unknown34C[400];
    StageSky m_Sky;
    float m_ParticleFadeStart; // metres from the camera: from here on a particle is seen less and less (0x140073A80, read)
    float m_ParticleFadeEnd;
    uint8_t m_Unknown538[8];
    StageParticleLight m_ParticleLight;
    float m_ParticleColor[4]; // of particles that are not lit (0x1403F70E0, read); white in every stage (measured)
    float m_ParticleBrightness;
    uint8_t m_Unknown5A8[8];
};

static_assert(offsetof(StageEnvironmentRecord, m_Sun) == 4);
static_assert(offsetof(StageEnvironmentRecord, m_SkyLight) == 32);
static_assert(offsetof(StageEnvironmentRecord, m_BouncedLight) == 88);
static_assert(offsetof(StageEnvironmentRecord, m_CharacterLight) == 136);
static_assert(offsetof(StageEnvironmentRecord, m_ManualEv) == 228);
static_assert(offsetof(StageEnvironmentRecord, m_ColorFilter) == 240);
static_assert(offsetof(StageEnvironmentRecord, m_ColorGradingIndex) == 308);
static_assert(offsetof(StageEnvironmentRecord, m_BloomIndex) == 316);
static_assert(offsetof(StageEnvironmentRecord, m_Dof) == 320);
static_assert(offsetof(StageEnvironmentRecord, m_Exposure) == 348);
static_assert(offsetof(StageEnvironmentRecord, m_DisplayMapIndex) == 396);
static_assert(offsetof(StageEnvironmentRecord, m_GradationMapIndex) == 400);
static_assert(offsetof(StageEnvironmentRecord, m_Gradient) == 404);
static_assert(offsetof(StageEnvironmentRecord, m_LightShaftIndex) == 444);
static_assert(offsetof(StageEnvironmentRecord, m_Reflections) == 448);
static_assert(offsetof(StageEnvironmentRecord, m_HeatShimmer) == 488);
static_assert(offsetof(StageEnvironmentRecord, m_Shadows) == 532);
static_assert(offsetof(StageEnvironmentRecord, m_Fogs) == 628);
static_assert(offsetof(StageEnvironmentRecord, m_Sky) == 1244);
static_assert(offsetof(StageEnvironmentRecord, m_ParticleFadeStart) == 1328);
static_assert(offsetof(StageEnvironmentRecord, m_ParticleLight) == 1344);
static_assert(offsetof(StageEnvironmentRecord, m_ParticleColor) == 1428);
static_assert(sizeof(StageEnvironmentRecord) == 1456);

/**
 * @brief What is different in some places of a stage: a record of <STAGE>_env.bxon, whose type is ExEnvironmentSettings. It holds for one
 * or more numbers, which are those of the map's areas, and only its groups whose switch is on count. 0x140362D60 (read).
 */
struct StageAreaRecord
{
    static constexpr uint32_t kDigitCount = 2;

    uint8_t m_Unknown0[16];
    int32_t m_NumberCount;
    tp::fnd::RelPtr<uint8_t> m_Numbers; // two bytes each: ones, then tens
    StageSun m_Sun;
    StageSkyLight m_SkyLight;
    StageSkyLight m_SecondSkyLight;
    StageBouncedLight m_BouncedLight;
    tp::rs::CharacterLight m_CharacterLight;
    float m_NearClip;
    float m_FarClip;
    float m_ManualEv;
    tp::gx::ColorFilterSetting m_ColorFilter;
    uint32_t m_ColorGradingIndex;
    uint32_t m_SsaoIndex;
    uint32_t m_BloomIndex;
    tp::gx::DofSetting m_Dof;
    StageExposure m_Exposure;
    uint32_t m_DisplayMapIndex;
    uint32_t m_GradationMapIndex;
    StageGradient m_Gradient;
    uint32_t m_LightStreakIndex;
    uint32_t m_LightShaftIndex;
    tp::gx::SsrSetting m_Reflections;
    tp::gx::HeatShimmerSetting m_HeatShimmer;
    StageShadows m_Shadows;
    StageFogs m_Fogs;
    StageSky m_Sky;
    uint8_t m_Unknown3AC[16];
    StageParticleLight m_ParticleLight;
    uint8_t m_Unknown410[29];
    uint8_t m_bHasParticleLight;
    uint8_t m_Unknown42E;
    uint8_t m_bHasSun;
    uint8_t m_bHasSky;
    uint8_t m_bHasSecondSky;
    uint8_t m_bHasBouncedLight;
    uint8_t m_bHasRimLight;
    uint8_t m_bHasReflector;
    uint8_t m_bHasEyes;
    uint8_t m_bHasManualEv;
    uint8_t m_bHasClipPlanes;
    uint8_t m_bHasShadows;
    uint8_t m_bHasShadowFade; // the two distances alone
    uint8_t m_bHasFog;
    uint8_t m_bHasHeightFog;
    uint8_t m_bHasVolumeFog;
    uint8_t m_bHasSkyTextureFog;
    uint8_t m_bHasCubemapFog;
    uint8_t m_bHasColorFilter;
    uint8_t m_bHasColorGrading;
    uint8_t m_bHasGradient;
    uint8_t m_bHasSsao;
    uint8_t m_bHasBloom;
    uint8_t m_bHasDof;
    uint8_t m_bHasExposure;
    uint8_t m_bHasDisplayMap;
    uint8_t m_bHasGradationMap;
    uint8_t m_bHasLightStreak;
    uint8_t m_bHasLightShaft;
    uint8_t m_bHasReflections;
    uint8_t m_bHasHeatShimmer;
    uint8_t m_Unknown44C;
    uint8_t m_bHasSkyPicture;
    uint8_t m_Unknown44E[2];

    /** @brief The numbers it holds for, by the place in the list. */
    uint32_t GetNumber(int32_t Index) const noexcept;
};

static_assert(offsetof(StageAreaRecord, m_Sun) == 24);
static_assert(offsetof(StageAreaRecord, m_SkyLight) == 52);
static_assert(offsetof(StageAreaRecord, m_BouncedLight) == 100);
static_assert(offsetof(StageAreaRecord, m_CharacterLight) == 148);
static_assert(offsetof(StageAreaRecord, m_ManualEv) == 248);
static_assert(offsetof(StageAreaRecord, m_ColorFilter) == 252);
static_assert(offsetof(StageAreaRecord, m_SsaoIndex) == 324);
static_assert(offsetof(StageAreaRecord, m_Dof) == 332);
static_assert(offsetof(StageAreaRecord, m_Exposure) == 360);
static_assert(offsetof(StageAreaRecord, m_DisplayMapIndex) == 408);
static_assert(offsetof(StageAreaRecord, m_Gradient) == 416);
static_assert(offsetof(StageAreaRecord, m_Reflections) == 460);
static_assert(offsetof(StageAreaRecord, m_HeatShimmer) == 500);
static_assert(offsetof(StageAreaRecord, m_Shadows) == 544);
static_assert(offsetof(StageAreaRecord, m_Fogs) == 640);
static_assert(offsetof(StageAreaRecord, m_ParticleLight) == 956);
static_assert(offsetof(StageAreaRecord, m_bHasParticleLight) == 1069);
static_assert(offsetof(StageAreaRecord, m_bHasSun) == 1071);
static_assert(offsetof(StageAreaRecord, m_bHasColorFilter) == 1087);
static_assert(offsetof(StageAreaRecord, m_bHasGradient) == 1089);
static_assert(offsetof(StageAreaRecord, m_bHasFog) == 1082);
static_assert(offsetof(StageAreaRecord, m_bHasSsao) == 1090);
static_assert(offsetof(StageAreaRecord, m_bHasDof) == 1092);
static_assert(offsetof(StageAreaRecord, m_bHasExposure) == 1093);
static_assert(offsetof(StageAreaRecord, m_bHasDisplayMap) == 1094);
static_assert(offsetof(StageAreaRecord, m_bHasReflections) == 1098);
static_assert(offsetof(StageAreaRecord, m_Sky) == 856);
static_assert(offsetof(StageAreaRecord, m_bHasSkyPicture) == 1101);
static_assert(sizeof(StageAreaRecord) == 1104);

/** @brief The way the sun's light goes. AppSceneEnvironmentManager, 0x140072670 (read). */
tp::K_MATH::CVector GetSunDirection(const StageSun& Sun) noexcept;

/** @brief What the records of the stages and of their areas name by number: all records of these files. */
struct StageSettingTables
{
    std::span<const tp::gx::DisplayMapSetting> m_DisplayMaps; // display_map_setting.bxon
    std::span<const tp::gx::BloomSetting> m_Blooms;           // bloom_setting.bxon
    std::span<const tp::gx::SsaoSetting> m_Occlusions;        // ssao_setting.bxon
    std::span<const ColorGradingPreset> m_Gradings;           // color_grading_setting.bxon
    std::span<const GradationMapRecord> m_GradationMaps;      // gradation_map_setting.bxon
    std::span<const tp::gx::LightStreakSetting> m_Streaks;    // light_streak_setting.bxon
    std::span<const tp::gx::LightShaftSetting> m_Shafts;      // light_shaft_setting.bxon
};

/** @brief The parameter files of the stages' surroundings. What retail calls the object that holds them is not known; the name is ours. */
class StageEnvironmentFiles
{
public:
    void Load(void) { m_Pack = tp::fwk::ResourceManager::GetInstance().Load("param/common/environment_common_param"); }
    void Finalize(void) { m_Pack = {}; }
    bool HasFiles(void) const { return static_cast<bool>(m_Pack); }
    bool IsLoading(void) const { return m_Pack && m_Pack->IsLoading(); }

    /** @brief The record of a stage, or null without the file. 0x1400713C0 (read), which takes the stage's name. */
    const StageEnvironmentRecord* FindStage(StageId Stage) const;

    /** @brief What is different in the areas of a stage, or of a scene; empty without the file. 0x140071EE0 (read). */
    std::span<const StageAreaRecord> FindAreas(const char* StageName) const;

    /** @brief A record, or null without the file or behind its end. 0x140071460 and 0x140071830 (read). */
    const tp::gx::BloomSetting* FindBloomSetting(uint32_t Index) const;
    const tp::gx::DisplayMapSetting* FindDisplayMapSetting(uint32_t Index) const;

    /** @brief All of them; empty without the files. */
    StageSettingTables GetTables(void) const;

private:
    template <typename Table>
    const Table* FindTable(const char* FileName) const;

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack;
};
