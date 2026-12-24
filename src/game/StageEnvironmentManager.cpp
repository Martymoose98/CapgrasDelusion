#include "game/StageEnvironmentManager.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <limits>
#include <numbers>

#include "capgras/Log.h"
#include "game/AppSceneEnvironmentManager.h"
#include "game/AssetManager.h"
#include "game/CGameTask.h"
#include "game/EnvironmentAreas.h"
#include "game/GameProgress.h"
#include "libtp/rs/LightUnits.h"

static constexpr float kFullChannel = 255.0f;

// ---- What a stage and its areas set --------------------------------------------------------------------------------

static void SetClamped(float (&Target)[4], const float (&Source)[4]) noexcept
{
    std::transform(std::begin(Source), std::end(Source), Target, [](float Value) { return std::clamp(Value, 0.0f, 1.0f); });
}

/** @brief Takes over a record of display_map_setting.bxon by its number, with a mistake of retail's: see below. */
static void SetDisplayMap(tp::gx::DisplayMapSetting& Target, std::span<const tp::gx::DisplayMapSetting> Settings, uint32_t Index)
{
    if (Index >= Settings.size())
    {
        return;
    }

    const float MidLength = Target.m_MidLength;
    Target = Settings[Index];

    // Retail writes the contrast twice, the second time with the middle's length, and never the length itself (0x140363A5B, 0x140365F5C).
    Target.m_Contrast = Settings[Index].m_MidLength;
    Target.m_MidLength = MidLength;
}

/** @brief Takes over a record by its number; one that there is not leaves everything as it is. */
template <typename Setting>
static void SetRecord(Setting& Target, std::span<const Setting> Settings, uint32_t Index)
{
    if (Index < Settings.size())
    {
        Target = Settings[Index];
    }
}

static tp::gx::ScreenGradientSetting MakeGradient(const StageGradient& Source) noexcept
{
    tp::gx::ScreenGradientSetting Result;
    Result.m_Direction[0] = std::cos(Source.m_Angle);
    Result.m_Direction[1] = std::sin(Source.m_Angle);
    Result.m_Offset = Source.m_Offset;
    Result.m_BandRange = Source.m_BandRange;
    Result.m_Exponent = Source.m_Exponent;
    std::copy(std::begin(Source.m_Color), std::end(Source.m_Color), Result.m_Color);
    Result.m_bEnabled = Source.m_bEnabled;
    Result.m_bShines = Source.m_bShines;

    return Result;
}

/** @brief Every colour goes through the curve for all of them first, then through its own. In 0x140362D60, from 0x140364145 on (read). */
static void SetGrading(tp::gx::ColorGradingSetting& Target, std::span<const ColorGradingPreset> Presets, uint32_t Index)
{
    static constexpr float kLastSample = tp::gx::ColorGradingSetting::kSampleCount - 1;

    if (Index >= Presets.size())
    {
        return;
    }

    const ColorGradingPreset& Preset = Presets[Index];
    Target.m_bEnabled = true; // retail's node is always there, whatever the curves are
    Target.m_MaxRange = Preset.m_MaxRange;

    for (uint32_t Sample = 0; Sample < tp::gx::ColorGradingSetting::kSampleCount; ++Sample)
    {
        const float Place = static_cast<float>(Sample) / kLastSample;
        const float In = Preset.m_Master.m_KeyCount != 0 ? Preset.m_Master.Evaluate(Place) : Place;

        for (uint32_t Color = 0; Color < ColorGradingPreset::kColorCount; ++Color)
        {
            Target.m_Samples[Sample][Color] = std::clamp(Preset.m_Colors[Color].Evaluate(In), 0.0f, 1.0f);
        }
    }
}

/**
 * @brief The filter of the colours is on wherever there is a stage, whatever its record says: 0x1403674E0 takes the switch from another byte
 * of the settings (0x14036A843, read; measured by running it), which 0x140361D10 sets to 1 and no record changes.
 */
static void SetColorFilter(tp::gx::ColorFilterSetting& Target, const tp::gx::ColorFilterSetting& Source) noexcept
{
    Target = Source;
    Target.m_bEnabled = 1;
}

static void SetGradation(StageSettings& Target, std::span<const GradationMapRecord> Records, uint32_t Index)
{
    if (Index < Records.size())
    {
        Target.m_Gradation = Records[Index].m_Setting;
        Target.m_GradationMapName = Records[Index].m_PackName.m_Text.Get();
    }
}

static SkyLightSettings MakeSkyLight(const StageSkyLight& Source) noexcept
{
    return { Source.m_DiffuseIntensity, Source.m_SpecularIntensity, Source.m_bHasReferenceEv != 0, Source.m_ReferenceEv,
             Source.m_PackName.m_Text.Get() };
}

static SkySettings MakeSky(const StageSky& Source) noexcept
{
    const auto Brighten = [](const float (&Color)[4], float Brightness, float (&Target)[4])
    { std::transform(std::begin(Color), std::end(Color), Target, [Brightness](float Value) { return Value * Brightness; }); };

    SkySettings Result = { Source.m_PackName.m_Text.Get(), Source.m_Scale, Source.m_Angles };
    Brighten(Source.m_MultipliedColor, Source.m_MultipliedBrightness, Result.m_MultipliedColor);
    Brighten(Source.m_AddedColor, Source.m_AddedBrightness, Result.m_AddedColor);

    return Result;
}

/** @brief A channel becomes a byte, cut off and not rounded. */
static uint8_t ToByte(float Channel) noexcept
{
    return static_cast<uint8_t>(std::clamp(Channel, 0.0f, 1.0f) * kFullChannel);
}

static ParticleLightSettings::Color ToBytes(const float (&Color)[4]) noexcept
{
    return { ToByte(Color[0]), ToByte(Color[1]), ToByte(Color[2]), ToByte(Color[3]) };
}

static ParticleLightSettings MakeParticleLight(const StageParticleLight& Source) noexcept
{
    ParticleLightSettings Result;
    Result.m_AmbientColor = ToBytes(Source.m_AmbientColor);
    Result.m_AmbientIntensity = Source.m_AmbientIntensity;
    Result.m_SunShare = Source.m_SunShare;
    Result.m_bHasOwnLight = Source.m_bHasOwnLight != 0;
    std::transform(std::begin(Source.m_Sides), std::end(Source.m_Sides), Result.m_Sides.begin(),
                   [](const StageParticleLight::Side& Side) -> ParticleLightSettings::Side
                   { return { ToBytes(Side.m_Color), Side.m_Intensity, Side.m_AngleX, Side.m_AngleY }; });

    return Result;
}

static StageSettings MakeSettings(const StageEnvironmentRecord& Stage, const StageSettingTables& Tables) noexcept
{
    StageSettings Result;
    Result.m_Sun = Stage.m_Sun;
    Result.m_SkyLight = MakeSkyLight(Stage.m_SkyLight);
    Result.m_SecondSkyLight = MakeSkyLight(Stage.m_SecondSkyLight);
    Result.m_Sky = MakeSky(Stage.m_Sky);
    Result.m_CharacterLight = Stage.m_CharacterLight;
    Result.m_NearClip = Stage.m_NearClip;
    Result.m_FarClip = Stage.m_FarClip;
    Result.m_ManualEv = Stage.m_ManualEv;
    Result.m_Exposure = Stage.m_Exposure;
    Result.m_Shadows = Stage.m_Shadows;
    Result.m_BouncedLight = Stage.m_BouncedLight;

    SetClamped(Result.m_Sun.m_Color, Stage.m_Sun.m_Color);
    SetClamped(Result.m_Shadows.m_Color, Stage.m_Shadows.m_Color);
    SetClamped(Result.m_BouncedLight.m_SkyColor, Stage.m_BouncedLight.m_SkyColor);
    SetDisplayMap(Result.m_DisplayMap, Tables.m_DisplayMaps, Stage.m_DisplayMapIndex);
    SetRecord(Result.m_Bloom, Tables.m_Blooms, Stage.m_BloomIndex);
    SetRecord(Result.m_Ssao, Tables.m_Occlusions, Stage.m_SsaoIndex);
    Result.m_Gradient = MakeGradient(Stage.m_Gradient);
    Result.m_Reflections = Stage.m_Reflections;
    Result.m_Dof = Stage.m_Dof;
    SetColorFilter(Result.m_ColorFilter, Stage.m_ColorFilter);
    SetGrading(Result.m_Grading, Tables.m_Gradings, Stage.m_ColorGradingIndex);
    SetGradation(Result, Tables.m_GradationMaps, Stage.m_GradationMapIndex);
    SetRecord(Result.m_LightStreak, Tables.m_Streaks, Stage.m_LightStreakIndex);
    SetRecord(Result.m_LightShaft, Tables.m_Shafts, Stage.m_LightShaftIndex);
    Result.m_HeatShimmer = Stage.m_HeatShimmer;
    Result.m_Fogs = Stage.m_Fogs;
    Result.m_CubemapFogName = Stage.m_Fogs.m_CubemapFog.GetPackNameInFile();

    for (size_t Channel = 0; Channel < std::size(Result.m_ParticleColor); ++Channel)
    {
        // On its way through the settings it is a colour of four bytes.
        const auto Byte = static_cast<float>(ToByte(Stage.m_ParticleColor[Channel]));
        Result.m_ParticleColor[Channel] = Byte / kFullChannel * Stage.m_ParticleBrightness;
    }

    Result.m_ParticleFadeStart = Stage.m_ParticleFadeStart;
    Result.m_ParticleFadeEnd = std::max(Stage.m_ParticleFadeStart, Stage.m_ParticleFadeEnd);
    Result.m_ParticleLight = MakeParticleLight(Stage.m_ParticleLight);

    return Result;
}

static void ApplyAreaFogs(StageSettings& Settings, const StageAreaRecord& Area) noexcept
{
    const StageFogs& Source = Area.m_Fogs;
    StageFogs& Target = Settings.m_Fogs;

    if (Area.m_bHasFog != 0)
    {
        Target.m_Fog = Source.m_Fog;
    }

    if (Area.m_bHasHeightFog != 0)
    {
        std::copy(std::begin(Source.m_HeightLayers), std::end(Source.m_HeightLayers), Target.m_HeightLayers);
        std::copy(std::begin(Source.m_bHeightLayers), std::end(Source.m_bHeightLayers), Target.m_bHeightLayers);
        Target.m_bHeightFog = Source.m_bHeightFog;
    }

    if (Area.m_bHasVolumeFog != 0)
    {
        Target.m_VolumeFog = Source.m_VolumeFog;
    }

    if (Area.m_bHasSkyTextureFog != 0)
    {
        Target.m_SkyTextureFog = Source.m_SkyTextureFog;
    }

    if (Area.m_bHasCubemapFog != 0)
    {
        Target.m_CubemapFog = Source.m_CubemapFog;
        Settings.m_CubemapFogName = Source.m_CubemapFog.GetPackNameInFile();
    }
}

/** @brief The switches of an area say which of its groups count. */
static void ApplyArea(StageSettings& Target, const StageAreaRecord& Area, const StageSettingTables& Tables) noexcept
{
    const tp::rs::CharacterLight& Light = Area.m_CharacterLight;
    tp::rs::CharacterLight& TargetLight = Target.m_CharacterLight;

    if (Area.m_bHasSun != 0)
    {
        Target.m_Sun = Area.m_Sun;
        SetClamped(Target.m_Sun.m_Color, Area.m_Sun.m_Color);
    }

    if (Area.m_bHasSky != 0)
    {
        Target.m_SkyLight = MakeSkyLight(Area.m_SkyLight);
    }

    if (Area.m_bHasSecondSky != 0)
    {
        Target.m_SecondSkyLight = MakeSkyLight(Area.m_SecondSkyLight);
    }

    if (Area.m_bHasSkyPicture != 0)
    {
        Target.m_Sky = MakeSky(Area.m_Sky);
    }

    if (Area.m_bHasBouncedLight != 0)
    {
        Target.m_BouncedLight = Area.m_BouncedLight;
        SetClamped(Target.m_BouncedLight.m_SkyColor, Area.m_BouncedLight.m_SkyColor);
    }

    if (Area.m_bHasRimLight != 0)
    {
        std::copy(std::begin(Light.m_RimColor), std::end(Light.m_RimColor), TargetLight.m_RimColor);
        TargetLight.m_RimIntensity = Light.m_RimIntensity;
        TargetLight.m_RimPower = Light.m_RimPower;
        TargetLight.m_RimAngleY = Light.m_RimAngleY;
        TargetLight.m_RimAngleX = Light.m_RimAngleX;
    }

    if (Area.m_bHasReflector != 0)
    {
        std::copy(std::begin(Light.m_ReflectorColor), std::end(Light.m_ReflectorColor), TargetLight.m_ReflectorColor);
        TargetLight.m_ReflectorIntensity = Light.m_ReflectorIntensity;
        TargetLight.m_ReflectorAngleY = Light.m_ReflectorAngleY;
        TargetLight.m_ReflectorAngleX = Light.m_ReflectorAngleX;
    }

    if (Area.m_bHasEyes != 0)
    {
        TargetLight.m_EyeLightScale = Light.m_EyeLightScale;
        std::copy(std::begin(Light.m_EyeLightFadeDistance), std::end(Light.m_EyeLightFadeDistance), TargetLight.m_EyeLightFadeDistance);
        TargetLight.m_EyeEmissiveCubeScale = Light.m_EyeEmissiveCubeScale;
        std::copy(std::begin(Light.m_EyeFixedLightOffset), std::end(Light.m_EyeFixedLightOffset), TargetLight.m_EyeFixedLightOffset);
        TargetLight.m_EyeSpecularityScale = Light.m_EyeSpecularityScale;
        TargetLight.m_bEyeFixedLight = Light.m_bEyeFixedLight;
    }

    if (Area.m_bHasManualEv != 0)
    {
        Target.m_ManualEv = Area.m_ManualEv;
    }

    if (Area.m_bHasClipPlanes != 0)
    {
        Target.m_NearClip = Area.m_NearClip;
        Target.m_FarClip = Area.m_FarClip;
    }

    if (Area.m_bHasShadows != 0)
    {
        Target.m_Shadows = Area.m_Shadows;
        SetClamped(Target.m_Shadows.m_Color, Area.m_Shadows.m_Color);
    }

    if (Area.m_bHasShadowFade != 0)
    {
        Target.m_Shadows.m_FadeStart = Area.m_Shadows.m_FadeStart;
        Target.m_Shadows.m_FadeEnd = Area.m_Shadows.m_FadeEnd;
    }

    if (Area.m_bHasExposure != 0)
    {
        Target.m_Exposure = Area.m_Exposure;
    }

    if (Area.m_bHasDisplayMap != 0)
    {
        SetDisplayMap(Target.m_DisplayMap, Tables.m_DisplayMaps, Area.m_DisplayMapIndex);
    }

    if (Area.m_bHasGradient != 0)
    {
        Target.m_Gradient = MakeGradient(Area.m_Gradient);
    }

    if (Area.m_bHasBloom != 0)
    {
        SetRecord(Target.m_Bloom, Tables.m_Blooms, Area.m_BloomIndex);
    }

    if (Area.m_bHasSsao != 0)
    {
        SetRecord(Target.m_Ssao, Tables.m_Occlusions, Area.m_SsaoIndex);
    }

    if (Area.m_bHasReflections != 0)
    {
        Target.m_Reflections = Area.m_Reflections;
    }

    if (Area.m_bHasParticleLight != 0)
    {
        Target.m_ParticleLight = MakeParticleLight(Area.m_ParticleLight);
    }

    if (Area.m_bHasDof != 0)
    {
        Target.m_Dof = Area.m_Dof;
    }

    if (Area.m_bHasColorFilter != 0)
    {
        SetColorFilter(Target.m_ColorFilter, Area.m_ColorFilter);
    }

    if (Area.m_bHasColorGrading != 0)
    {
        SetGrading(Target.m_Grading, Tables.m_Gradings, Area.m_ColorGradingIndex);
    }

    if (Area.m_bHasGradationMap != 0)
    {
        SetGradation(Target, Tables.m_GradationMaps, Area.m_GradationMapIndex);
    }

    if (Area.m_bHasLightStreak != 0)
    {
        SetRecord(Target.m_LightStreak, Tables.m_Streaks, Area.m_LightStreakIndex);
    }

    if (Area.m_bHasLightShaft != 0)
    {
        SetRecord(Target.m_LightShaft, Tables.m_Shafts, Area.m_LightShaftIndex);
    }

    if (Area.m_bHasHeatShimmer != 0)
    {
        Target.m_HeatShimmer = Area.m_HeatShimmer;
    }

    ApplyAreaFogs(Target, Area);
}

StageEnvironmentManager& StageEnvironmentManager::GetInstance(void)
{
    static StageEnvironmentManager s_Instance;

    return s_Instance;
}

void StageEnvironmentManager::LoadFiles(void)
{
    if (!m_Files.HasFiles())
    {
        m_Files.Load();
    }
}

void StageEnvironmentManager::Finalize(void)
{
    m_Files.Finalize();
    m_Numbers.clear();
    m_Number = kNoNumber;
}

bool StageEnvironmentManager::SetStageOfMap(const char* MapName)
{
    const StageId Stage = FindStageOfMap(MapName);
    const StageEnvironmentRecord* Record = m_Files.FindStage(Stage);

    if (Record == nullptr)
    {
        return false;
    }

    const std::span<const StageAreaRecord> Areas = m_Files.FindAreas(MakeStageName(MapName).c_str());
    SetStage(*Record, Areas, m_Files.GetTables());
    capgras::Log("%s: surroundings %u, %zu records for its areas", MapName, static_cast<uint32_t>(Stage), Areas.size());

    return ChangeToPattern(EnvironmentAreas::kMapPattern, 0.0f); // in 0x140711460 (read)
}

bool StageEnvironmentManager::AddEventStage(const char* EventName)
{
    if (m_Numbers.empty())
    {
        return false;
    }

    const std::span<const StageAreaRecord> Areas = m_Files.FindAreas(EventName);
    m_Numbers.resize(kNumberCount);
    m_Numbers.resize(kNumberCount + kEventNumberCount, m_Base);
    ApplyAreas(kNumberCount, kEventNumberCount, Areas, m_Files.GetTables());

    // All pictures of the scene's areas, so that none is missing when a cut asks for it. Retail loads them here as well.
    for (uint32_t Number = kNumberCount; Number < m_Numbers.size(); ++Number)
    {
        const StageSettings& Settings = m_Numbers[Number];

        for (const char* const pPack : { Settings.m_SkyLight.m_PackName, Settings.m_SecondSkyLight.m_PackName, Settings.m_Sky.m_PackName,
                                         Settings.m_GradationMapName, Settings.m_CubemapFogName })
        {
            if (pPack != nullptr)
            {
                AssetManager::GetInstance().Load(AssetManager::Owner::EventScene, pPack);
            }
        }
    }

    return !Areas.empty();
}

/** @brief What the records say, over the settings of a part of the numbers. */
void StageEnvironmentManager::ApplyAreas(uint32_t First, uint32_t Count, std::span<const StageAreaRecord> Areas,
                                         const StageSettingTables& Tables)
{
    for (const StageAreaRecord& Area : Areas)
    {
        for (int32_t Index = 0; Index < Area.m_NumberCount; ++Index)
        {
            if (const uint32_t Number = Area.GetNumber(Index); Number < Count)
            {
                ApplyArea(m_Numbers[First + Number], Area, Tables);
            }
        }
    }
}

bool StageEnvironmentManager::SetStage(StageId Stage)
{
    const StageEnvironmentRecord* Record = m_Files.FindStage(Stage);

    if (Record == nullptr)
    {
        return false;
    }

    SetStage(*Record, {}, m_Files.GetTables());

    return ChangeTo(EnvironmentAreas::kMapPattern, 0.0f);
}

void StageEnvironmentManager::SetStage(const StageEnvironmentRecord& Stage, std::span<const StageAreaRecord> Areas,
                                       const StageSettingTables& Tables)
{
    m_Base = MakeSettings(Stage, Tables);
    m_Numbers.assign(kNumberCount, m_Base);
    m_Number = kNoNumber;
    ApplyAreas(0, kNumberCount, Areas, Tables);

    if (Stage.m_Exposure.m_CurveIndex != 0)
    {
        capgras::NotBuilt(0x1407DFBE0, "the curve that shifts an automatic exposure");
    }
}

// ---- From one to another -------------------------------------------------------------------------------------------

static float Blend(float From, float To, float Share) noexcept
{
    static constexpr float kSmallest = std::numeric_limits<float>::epsilon();

    const float Value = Share >= 1.0f ? To : From + (To - From) * Share;

    return std::abs(Value) < kSmallest ? 0.0f : Value;
}

static tp::K_MATH::CVector Blend(const tp::K_MATH::CVector& From, const tp::K_MATH::CVector& To, float Share) noexcept
{
    return { Blend(From.m_X, To.m_X, Share), Blend(From.m_Y, To.m_Y, Share), Blend(From.m_Z, To.m_Z, Share) };
}

template <size_t Count>
static void Blend(float (&Target)[Count], const float (&From)[Count], const float (&To)[Count], float Share) noexcept
{
    std::transform(std::begin(From), std::end(From), std::begin(To), Target, [Share](float A, float B) { return Blend(A, B, Share); });
}

static void BlendPictureEffects(StageSettings& Target, const StageSettings& From, const StageSettings& To, float Share) noexcept
{
    const tp::gx::DisplayMapSetting& MapFrom = From.m_DisplayMap;
    const tp::gx::DisplayMapSetting& MapTo = To.m_DisplayMap;
    tp::gx::DisplayMapSetting& Map = Target.m_DisplayMap;
    Map.m_Exposure = Blend(MapFrom.m_Exposure, MapTo.m_Exposure, Share);
    Map.m_Unknown4 = Blend(MapFrom.m_Unknown4, MapTo.m_Unknown4, Share);
    Map.m_Contrast = Blend(MapFrom.m_Contrast, MapTo.m_Contrast, Share);
    Map.m_MidStart = Blend(MapFrom.m_MidStart, MapTo.m_MidStart, Share);
    Map.m_MidLength = Blend(MapFrom.m_MidLength, MapTo.m_MidLength, Share);
    Map.m_Toe = Blend(MapFrom.m_Toe, MapTo.m_Toe, Share);
    Map.m_ToeOffset = Blend(MapFrom.m_ToeOffset, MapTo.m_ToeOffset, Share);
    Map.m_InuiS = Blend(MapFrom.m_InuiS, MapTo.m_InuiS, Share);
    Map.m_InuiM = Blend(MapFrom.m_InuiM, MapTo.m_InuiM, Share);
    Map.m_InuiA = Blend(MapFrom.m_InuiA, MapTo.m_InuiA, Share);

    for (uint32_t Index = 0; Index < tp::gx::DisplayMapSetting::kPointCount; ++Index)
    {
        Blend(Map.m_Points[Index], MapFrom.m_Points[Index], MapTo.m_Points[Index], Share);
    }

    const tp::gx::ScreenGradientSetting& GradientFrom = From.m_Gradient;
    const tp::gx::ScreenGradientSetting& GradientTo = To.m_Gradient;
    tp::gx::ScreenGradientSetting& Gradient = Target.m_Gradient;
    Blend(Gradient.m_Direction, GradientFrom.m_Direction, GradientTo.m_Direction, Share);
    Gradient.m_Offset = Blend(GradientFrom.m_Offset, GradientTo.m_Offset, Share);
    Gradient.m_BandRange = Blend(GradientFrom.m_BandRange, GradientTo.m_BandRange, Share);
    Gradient.m_Exponent = Blend(GradientFrom.m_Exponent, GradientTo.m_Exponent, Share);
    Blend(Gradient.m_Color, GradientFrom.m_Color, GradientTo.m_Color, Share);

    tp::gx::BloomSetting& Bloom = Target.m_Bloom;
    Bloom.m_Intensity = Blend(From.m_Bloom.m_Intensity, To.m_Bloom.m_Intensity, Share);
    Bloom.m_Unknown4 = Blend(From.m_Bloom.m_Unknown4, To.m_Bloom.m_Unknown4, Share);
    Bloom.m_Threshold = Blend(From.m_Bloom.m_Threshold, To.m_Bloom.m_Threshold, Share);
    Bloom.m_UpperLimit = Blend(From.m_Bloom.m_UpperLimit, To.m_Bloom.m_UpperLimit, Share);
    Bloom.m_Deviation = Blend(From.m_Bloom.m_Deviation, To.m_Bloom.m_Deviation, Share);
    Bloom.m_BlurRate = Blend(From.m_Bloom.m_BlurRate, To.m_Bloom.m_BlurRate, Share);
    Bloom.m_BaseRate = Blend(From.m_Bloom.m_BaseRate, To.m_Bloom.m_BaseRate, Share);
    Bloom.m_LevelWeight = Blend(From.m_Bloom.m_LevelWeight, To.m_Bloom.m_LevelWeight, Share);

    tp::gx::SsaoSetting& Occlusion = Target.m_Ssao;
    Occlusion.m_Radius = Blend(From.m_Ssao.m_Radius, To.m_Ssao.m_Radius, Share);
    Occlusion.m_Bias = Blend(From.m_Ssao.m_Bias, To.m_Ssao.m_Bias, Share);
    Occlusion.m_Intensity = Blend(From.m_Ssao.m_Intensity, To.m_Ssao.m_Intensity, Share);
    Occlusion.m_AoScale = Blend(From.m_Ssao.m_AoScale, To.m_Ssao.m_AoScale, Share);
    Occlusion.m_Sharpness = Blend(From.m_Ssao.m_Sharpness, To.m_Ssao.m_Sharpness, Share);

    const tp::gx::SsrSetting& RaysFrom = From.m_Reflections;
    const tp::gx::SsrSetting& RaysTo = To.m_Reflections;
    tp::gx::SsrSetting& Rays = Target.m_Reflections;
    Rays.m_MinThickness = Blend(RaysFrom.m_MinThickness, RaysTo.m_MinThickness, Share);
    Rays.m_MaxThickness = Blend(RaysFrom.m_MaxThickness, RaysTo.m_MaxThickness, Share);
    Rays.m_ThicknessMaxDistance = Blend(RaysFrom.m_ThicknessMaxDistance, RaysTo.m_ThicknessMaxDistance, Share);
    Rays.m_TemporalRate = Blend(RaysFrom.m_TemporalRate, RaysTo.m_TemporalRate, Share);
    Rays.m_Sharpness = Blend(RaysFrom.m_Sharpness, RaysTo.m_Sharpness, Share);
    Rays.m_Intensity = Blend(RaysFrom.m_Intensity, RaysTo.m_Intensity, Share);
}

/** @brief The same for the depth of field, for what changes the colours, and for the effects that few stages have. */
static void BlendLesserEffects(StageSettings& Target, const StageSettings& From, const StageSettings& To, float Share) noexcept
{
    Target.m_Dof.m_FocalDistance = Blend(From.m_Dof.m_FocalDistance, To.m_Dof.m_FocalDistance, Share);
    Target.m_Dof.m_FocalRange = Blend(From.m_Dof.m_FocalRange, To.m_Dof.m_FocalRange, Share);
    Target.m_Dof.m_FrontRange = Blend(From.m_Dof.m_FrontRange, To.m_Dof.m_FrontRange, Share);
    Target.m_Dof.m_BackRange = Blend(From.m_Dof.m_BackRange, To.m_Dof.m_BackRange, Share);
    Target.m_Dof.m_Deviation = Blend(From.m_Dof.m_Deviation, To.m_Dof.m_Deviation, Share);
    Target.m_Dof.m_LuminanceLimit = Blend(From.m_Dof.m_LuminanceLimit, To.m_Dof.m_LuminanceLimit, Share);

    const tp::gx::ColorFilterSetting& FilterFrom = From.m_ColorFilter;
    const tp::gx::ColorFilterSetting& FilterTo = To.m_ColorFilter;
    tp::gx::ColorFilterSetting& Filter = Target.m_ColorFilter;
    Filter.m_Contrast = Blend(FilterFrom.m_Contrast, FilterTo.m_Contrast, Share);
    Filter.m_Hue = Blend(FilterFrom.m_Hue, FilterTo.m_Hue, Share);
    Filter.m_Saturation = Blend(FilterFrom.m_Saturation, FilterTo.m_Saturation, Share);
    Filter.m_Gain = Blend(FilterFrom.m_Gain, FilterTo.m_Gain, Share);
    Filter.m_Grayscale = Blend(FilterFrom.m_Grayscale, FilterTo.m_Grayscale, Share);
    Filter.m_Sepia = Blend(FilterFrom.m_Sepia, FilterTo.m_Sepia, Share);
    Filter.m_Temperature = Blend(FilterFrom.m_Temperature, FilterTo.m_Temperature, Share);
    Filter.m_NeutralTemperature = Blend(FilterFrom.m_NeutralTemperature, FilterTo.m_NeutralTemperature, Share);
    Blend(Filter.m_Offset, FilterFrom.m_Offset, FilterTo.m_Offset, Share);
    Blend(Filter.m_Scale, FilterFrom.m_Scale, FilterTo.m_Scale, Share);
    Filter.m_Tint = Blend(FilterFrom.m_Tint, FilterTo.m_Tint, Share);
    Filter.m_NeutralTint = Blend(FilterFrom.m_NeutralTint, FilterTo.m_NeutralTint, Share);

    const tp::gx::GradationMapSetting& MapFrom = From.m_Gradation;
    const tp::gx::GradationMapSetting& MapTo = To.m_Gradation;
    Target.m_Gradation.m_GreatestLuma = Blend(MapFrom.m_GreatestLuma, MapTo.m_GreatestLuma, Share);
    Target.m_Gradation.m_LeastLuma = Blend(MapFrom.m_LeastLuma, MapTo.m_LeastLuma, Share);
    Target.m_Gradation.m_BlendFactor = Blend(MapFrom.m_BlendFactor, MapTo.m_BlendFactor, Share);
    Target.m_Gradation.m_Gamma = Blend(MapFrom.m_Gamma, MapTo.m_Gamma, Share);

    Target.m_LightStreak.m_Decay = Blend(From.m_LightStreak.m_Decay, To.m_LightStreak.m_Decay, Share);
    Target.m_LightStreak.m_Exposure = Blend(From.m_LightStreak.m_Exposure, To.m_LightStreak.m_Exposure, Share);

    const tp::gx::LightShaftSetting& ShaftFrom = From.m_LightShaft;
    const tp::gx::LightShaftSetting& ShaftTo = To.m_LightShaft;
    tp::gx::LightShaftSetting& Shaft = Target.m_LightShaft;
    Shaft.m_Zenith = Blend(ShaftFrom.m_Zenith, ShaftTo.m_Zenith, Share);
    Shaft.m_Azimuth = Blend(ShaftFrom.m_Azimuth, ShaftTo.m_Azimuth, Share);
    Shaft.m_DepthThreshold = Blend(ShaftFrom.m_DepthThreshold, ShaftTo.m_DepthThreshold, Share);
    Shaft.m_Intensity = Blend(ShaftFrom.m_Intensity, ShaftTo.m_Intensity, Share);
    Shaft.m_Radius = Blend(ShaftFrom.m_Radius, ShaftTo.m_Radius, Share);
    Shaft.m_Decay = Blend(ShaftFrom.m_Decay, ShaftTo.m_Decay, Share);
    Shaft.m_NoiseFrequency = Blend(ShaftFrom.m_NoiseFrequency, ShaftTo.m_NoiseFrequency, Share);

    const tp::gx::HeatShimmerSetting& AirFrom = From.m_HeatShimmer;
    const tp::gx::HeatShimmerSetting& AirTo = To.m_HeatShimmer;
    tp::gx::HeatShimmerSetting& Air = Target.m_HeatShimmer;
    Blend(Air.m_Scale0, AirFrom.m_Scale0, AirTo.m_Scale0, Share);
    Blend(Air.m_Scale1, AirFrom.m_Scale1, AirTo.m_Scale1, Share);
    Blend(Air.m_Speed, AirFrom.m_Speed, AirTo.m_Speed, Share);
    Blend(Air.m_Strength, AirFrom.m_Strength, AirTo.m_Strength, Share);
    Air.m_StartDistance = Blend(AirFrom.m_StartDistance, AirTo.m_StartDistance, Share);
    Air.m_InterpolateDistance = Blend(AirFrom.m_InterpolateDistance, AirTo.m_InterpolateDistance, Share);

    Target.m_Grading.m_MaxRange = Blend(From.m_Grading.m_MaxRange, To.m_Grading.m_MaxRange, Share);

    for (uint32_t Sample = 0; Sample < tp::gx::ColorGradingSetting::kSampleCount; ++Sample)
    {
        Blend(Target.m_Grading.m_Samples[Sample], From.m_Grading.m_Samples[Sample], To.m_Grading.m_Samples[Sample], Share);
    }
}

/** @brief The reference EV changes at once, like the picture that it belongs to. */
static void Blend(SkyLightSettings& Target, const SkyLightSettings& From, const SkyLightSettings& To, float Share) noexcept
{
    Target.m_DiffuseIntensity = Blend(From.m_DiffuseIntensity, To.m_DiffuseIntensity, Share);
    Target.m_SpecularIntensity = Blend(From.m_SpecularIntensity, To.m_SpecularIntensity, Share);
}

static void Blend(SkySettings& Target, const SkySettings& From, const SkySettings& To, float Share) noexcept
{
    Target.m_Scale = Blend(From.m_Scale, To.m_Scale, Share);
    Target.m_Angles = Blend(From.m_Angles, To.m_Angles, Share);
    Blend(Target.m_MultipliedColor, From.m_MultipliedColor, To.m_MultipliedColor, Share);
    Blend(Target.m_AddedColor, From.m_AddedColor, To.m_AddedColor, Share);
}

static void Blend(ParticleLightSettings::Color& Target, const ParticleLightSettings::Color& From, const ParticleLightSettings::Color& To,
                  float Share) noexcept
{
    std::transform(From.begin(), From.end(), To.begin(), Target.begin(), [Share](uint8_t Left, uint8_t Right)
                   { return static_cast<uint8_t>(Blend(static_cast<float>(Left), static_cast<float>(Right), Share)); });
}

/** @brief Retail leaves the angles out, so the lights jump to their new sides when the way ends (measured: 0x1403674E0 in an emulator). */
static void Blend(ParticleLightSettings& Target, const ParticleLightSettings& From, const ParticleLightSettings& To, float Share) noexcept
{
    Blend(Target.m_AmbientColor, From.m_AmbientColor, To.m_AmbientColor, Share);
    Target.m_AmbientIntensity = Blend(From.m_AmbientIntensity, To.m_AmbientIntensity, Share);
    Target.m_SunShare = Blend(From.m_SunShare, To.m_SunShare, Share);

    for (size_t Index = 0; Index < Target.m_Sides.size(); ++Index)
    {
        const ParticleLightSettings::Side& SideFrom = From.m_Sides[Index];
        ParticleLightSettings::Side& Side = Target.m_Sides[Index];
        Blend(Side.m_Color, SideFrom.m_Color, To.m_Sides[Index].m_Color, Share);
        Side.m_Intensity = Blend(SideFrom.m_Intensity, To.m_Sides[Index].m_Intensity, Share);
        Side.m_AngleX = SideFrom.m_AngleX;
        Side.m_AngleY = SideFrom.m_AngleY;
    }
}

static StageSettings Blend(const StageSettings& From, const StageSettings& To, float Share) noexcept
{
    // What is not named below, the switches and whole numbers, is the target's from the start.
    StageSettings Result = To;

    Blend(Result.m_Sun.m_Color, From.m_Sun.m_Color, To.m_Sun.m_Color, Share);
    Result.m_Sun.m_Intensity = Blend(From.m_Sun.m_Intensity, To.m_Sun.m_Intensity, Share);
    Result.m_Sun.m_Zenith = Blend(From.m_Sun.m_Zenith, To.m_Sun.m_Zenith, Share);
    Result.m_Sun.m_Azimuth = Blend(From.m_Sun.m_Azimuth, To.m_Sun.m_Azimuth, Share);
    Blend(Result.m_SkyLight, From.m_SkyLight, To.m_SkyLight, Share);
    Blend(Result.m_SecondSkyLight, From.m_SecondSkyLight, To.m_SecondSkyLight, Share);
    Blend(Result.m_Sky, From.m_Sky, To.m_Sky, Share);

    const tp::rs::CharacterLight& LightFrom = From.m_CharacterLight;
    const tp::rs::CharacterLight& LightTo = To.m_CharacterLight;
    tp::rs::CharacterLight& Light = Result.m_CharacterLight;
    Blend(Light.m_RimColor, LightFrom.m_RimColor, LightTo.m_RimColor, Share);
    Light.m_RimIntensity = Blend(LightFrom.m_RimIntensity, LightTo.m_RimIntensity, Share);
    Light.m_RimPower = Blend(LightFrom.m_RimPower, LightTo.m_RimPower, Share);
    Light.m_RimAngleY = Blend(LightFrom.m_RimAngleY, LightTo.m_RimAngleY, Share);
    Light.m_RimAngleX = Blend(LightFrom.m_RimAngleX, LightTo.m_RimAngleX, Share);
    Blend(Light.m_ReflectorColor, LightFrom.m_ReflectorColor, LightTo.m_ReflectorColor, Share);
    Light.m_ReflectorIntensity = Blend(LightFrom.m_ReflectorIntensity, LightTo.m_ReflectorIntensity, Share);
    Light.m_ReflectorAngleY = Blend(LightFrom.m_ReflectorAngleY, LightTo.m_ReflectorAngleY, Share);
    Light.m_ReflectorAngleX = Blend(LightFrom.m_ReflectorAngleX, LightTo.m_ReflectorAngleX, Share);
    Light.m_EyeLightScale = Blend(LightFrom.m_EyeLightScale, LightTo.m_EyeLightScale, Share);
    Blend(Light.m_EyeLightFadeDistance, LightFrom.m_EyeLightFadeDistance, LightTo.m_EyeLightFadeDistance, Share);
    Light.m_EyeEmissiveCubeScale = Blend(LightFrom.m_EyeEmissiveCubeScale, LightTo.m_EyeEmissiveCubeScale, Share);
    Blend(Light.m_EyeFixedLightOffset, LightFrom.m_EyeFixedLightOffset, LightTo.m_EyeFixedLightOffset, Share);
    Light.m_EyeSpecularityScale = Blend(LightFrom.m_EyeSpecularityScale, LightTo.m_EyeSpecularityScale, Share);

    Result.m_NearClip = Blend(From.m_NearClip, To.m_NearClip, Share);
    Result.m_FarClip = Blend(From.m_FarClip, To.m_FarClip, Share);
    Result.m_ManualEv = Blend(From.m_ManualEv, To.m_ManualEv, Share);

    // From an automatic exposure to a fixed one there are no limits to go to.
    const bool LosesLimits = From.m_Exposure.m_bIsAutomatic != 0 && To.m_Exposure.m_bIsAutomatic == 0;
    const float LimitShare = LosesLimits ? 1.0f : Share;
    Result.m_Exposure.m_LeastEv = Blend(From.m_Exposure.m_LeastEv, To.m_Exposure.m_LeastEv, LimitShare);
    Result.m_Exposure.m_GreatestEv = Blend(From.m_Exposure.m_GreatestEv, To.m_Exposure.m_GreatestEv, LimitShare);
    Result.m_Exposure.m_Compensation = Blend(From.m_Exposure.m_Compensation, To.m_Exposure.m_Compensation, Share);
    Result.m_Exposure.m_Speed = Blend(From.m_Exposure.m_Speed, To.m_Exposure.m_Speed, Share);
    Blend(Result.m_Exposure.m_Measure, From.m_Exposure.m_Measure, To.m_Exposure.m_Measure, Share);

    const StageShadows& ShadowsFrom = From.m_Shadows;
    const StageShadows& ShadowsTo = To.m_Shadows;
    StageShadows& Shadows = Result.m_Shadows;
    Blend(Shadows.m_Color, ShadowsFrom.m_Color, ShadowsTo.m_Color, Share);
    Blend(Shadows.m_ConstantBias, ShadowsFrom.m_ConstantBias, ShadowsTo.m_ConstantBias, Share);
    Shadows.m_SlopeScaleBias = Blend(ShadowsFrom.m_SlopeScaleBias, ShadowsTo.m_SlopeScaleBias, Share);
    Shadows.m_SplitRatio = Blend(ShadowsFrom.m_SplitRatio, ShadowsTo.m_SplitRatio, Share);
    Shadows.m_NormalOffsetScale = ShadowsFrom.m_NormalOffsetScale; // retail leaves it out (0x14036BB03), so it jumps at the end
    Blend(Shadows.m_Splits, ShadowsFrom.m_Splits, ShadowsTo.m_Splits, Share);
    Shadows.m_BlurSharpness = Blend(ShadowsFrom.m_BlurSharpness, ShadowsTo.m_BlurSharpness, Share);
    Shadows.m_BlendBand = Blend(ShadowsFrom.m_BlendBand, ShadowsTo.m_BlendBand, Share);
    Blend(Shadows.m_CameraBias, ShadowsFrom.m_CameraBias, ShadowsTo.m_CameraBias, Share);
    Shadows.m_FadeStart = Blend(ShadowsFrom.m_FadeStart, ShadowsTo.m_FadeStart, Share);
    Shadows.m_FadeEnd = Blend(ShadowsFrom.m_FadeEnd, ShadowsTo.m_FadeEnd, Share);

    const StageBouncedLight& BouncedFrom = From.m_BouncedLight;
    const StageBouncedLight& BouncedTo = To.m_BouncedLight;
    StageBouncedLight& Bounced = Result.m_BouncedLight;
    Bounced.m_Strength = Blend(BouncedFrom.m_Strength, BouncedTo.m_Strength, Share);
    Bounced.m_Sun = Blend(BouncedFrom.m_Sun, BouncedTo.m_Sun, Share);
    Bounced.m_SpotLights = Blend(BouncedFrom.m_SpotLights, BouncedTo.m_SpotLights, Share);
    Bounced.m_PointLights = Blend(BouncedFrom.m_PointLights, BouncedTo.m_PointLights, Share);
    Bounced.m_RectangleLights = Blend(BouncedFrom.m_RectangleLights, BouncedTo.m_RectangleLights, Share);
    Blend(Bounced.m_SkyColor, BouncedFrom.m_SkyColor, BouncedTo.m_SkyColor, Share);
    Bounced.m_SkyIntensity = Blend(BouncedFrom.m_SkyIntensity, BouncedTo.m_SkyIntensity, Share);
    Bounced.m_ProbeDistance = Blend(BouncedFrom.m_ProbeDistance, BouncedTo.m_ProbeDistance, Share);

    BlendPictureEffects(Result, From, To, Share);
    BlendLesserEffects(Result, From, To, Share);
    Result.m_Fogs = BlendFogs(From.m_Fogs, To.m_Fogs, Share);
    std::copy(std::begin(To.m_ParticleColor), std::end(To.m_ParticleColor), Result.m_ParticleColor);
    Result.m_ParticleFadeStart = To.m_ParticleFadeStart;
    Result.m_ParticleFadeEnd = To.m_ParticleFadeEnd;
    Blend(Result.m_ParticleLight, From.m_ParticleLight, To.m_ParticleLight, Share);

    return Result;
}

uint32_t StageEnvironmentManager::AddWeather(uint32_t Pattern) noexcept
{
    static constexpr int32_t kWeatherCounter = 101;
    static constexpr int32_t kLastWeather = 4; // a higher number is none
    static constexpr uint32_t kPatternsPerWeather = 10;
    static constexpr int32_t kDarkFrom = 301;
    static constexpr int32_t kDarkUntil = 310;
    static constexpr const char* kMapWithItsOwn = "A_MOUNT_ROBOT_10";

    const GameProgress& Progress = GameProgress::GetInstance();
    const int32_t Weather = Progress.GetCounter(GameProgress::Set::Game, kWeatherCounter);
    const bool IsDark = Progress.IsFlagOn(GameProgress::Set::Game, kDarkFrom) && !Progress.IsFlagOn(GameProgress::Set::Game, kDarkUntil);
    uint32_t Number = Pattern + (Weather <= kLastWeather ? static_cast<uint32_t>(Weather) * kPatternsPerWeather : 0);

    if (Number < kNumberCount && IsDark && strcmp(CGameTask::GetInstance().GetMapName(), kMapWithItsOwn) != 0)
    {
        Number += kPatternsPerWeather;
    }

    return Number;
}

bool StageEnvironmentManager::ChangeTo(uint32_t Number, float Seconds)
{
    if (Number >= m_Numbers.size())
    {
        return false;
    }

    m_From = m_Number != kNoNumber ? m_Current : m_Numbers[Number];
    m_To = m_Numbers[Number];
    // The pictures change when they are loaded, whatever the seconds say.
    if (m_Files.HasFiles())
    {
        AppSceneEnvironmentManager::GetInstance().SetSkyLight(m_To.m_SkyLight.m_PackName);
        AppSceneEnvironmentManager::GetInstance().SetSecondSkyLight(m_To.m_SecondSkyLight.m_PackName);
        AppSceneEnvironmentManager::GetInstance().SetSkyTexture(m_To.m_Sky.m_PackName);
        AppSceneEnvironmentManager::GetInstance().SetGradationMap(m_To.m_GradationMapName);
        AppSceneEnvironmentManager::GetInstance().SetCubemapFog(m_To.m_CubemapFogName);
    }

    m_Number = Number;
    m_Seconds = Seconds;
    m_Passed = 0.0f;

    if (Seconds <= 0.0f)
    {
        m_Current = m_To;
    }

    return true;
}

void StageEnvironmentManager::Update(float DeltaSeconds)
{
    if (m_Number == kNoNumber)
    {
        return;
    }

    if (m_Passed >= m_Seconds)
    {
        m_Current = m_To;
        return;
    }

    m_Passed += DeltaSeconds;
    m_Current = Blend(m_From, m_To, std::clamp(m_Passed / m_Seconds, 0.0f, 1.0f));
}

// ---- To the renderer -----------------------------------------------------------------------------------------------

tp::rs::SunLight MakeSunLight(const StageSettings& Settings) noexcept
{
    static constexpr uint32_t kNoCascades = 0xFF; // counts as the first alone

    const StageShadows& Source = Settings.m_Shadows;
    const uint32_t LastCascade = Source.m_LastCascade != kNoCascades ? Source.m_LastCascade : 0;

    tp::rs::SunLight Sun;
    std::copy_n(Settings.m_Sun.m_Color, std::size(Sun.m_Color), Sun.m_Color);
    Sun.m_Intensity = Settings.m_Sun.m_Intensity;
    Sun.m_Direction = GetSunDirection(Settings.m_Sun);

    tp::rs::SunShadowSettings& Shadows = Sun.m_Shadows;
    Shadows.m_CascadeCount = std::min(LastCascade + 1, tp::rs::kMaxCascades);
    Shadows.m_SplitMode = static_cast<tp::rs::SunShadowSettings::SplitMode>(Source.m_SplitMode);
    Shadows.m_SplitRatio = Source.m_SplitRatio;
    std::copy(std::begin(Source.m_ConstantBias), std::end(Source.m_ConstantBias), Shadows.m_ConstantBias.begin());
    std::copy(std::begin(Source.m_CameraBias), std::end(Source.m_CameraBias), Shadows.m_CameraBias.begin());
    Shadows.m_SlopeScaleBias = Source.m_SlopeScaleBias;
    Shadows.m_NormalOffsetScale = Source.m_NormalOffsetScale;
    Shadows.m_BlendBand = Source.m_BlendBand;
    std::copy_n(Source.m_Color, Shadows.m_Color.size(), Shadows.m_Color.begin());
    Shadows.m_FadeStart = Source.m_FadeStart;
    Shadows.m_FadeEnd = Source.m_FadeEnd;
    std::copy(std::begin(Source.m_Splits), std::end(Source.m_Splits), Shadows.m_Splits.begin());

    Sun.m_ShadowBlur.m_bIsSmooth = Source.m_bIsSmooth != 0;
    Sun.m_ShadowBlur.m_Sharpness = Source.m_BlurSharpness;

    return Sun;
}

tp::gx::ExposureSettings MakeExposureSettings(const StageSettings& Settings) noexcept
{
    const StageExposure& Source = Settings.m_Exposure;

    return {
        Source.m_bIsAutomatic != 0, Source.m_LeastEv, Source.m_GreatestEv, Source.m_Compensation, Source.m_Speed, Settings.m_ManualEv
    };
}

tp::gx::LuminanceMeasure MakeLuminanceMeasure(const StageSettings& Settings) noexcept
{
    const StageExposure& Source = Settings.m_Exposure;
    const auto& [CenterX, CenterY, Area, CenterWeight, PixelLimit, SkyEv] = Source.m_Measure;

    return { Source.m_bIsAutomatic != 0, { CenterX, CenterY }, Area, CenterWeight, PixelLimit, SkyEv };
}

tp::gi::GiSettings MakeGiSettings(const StageSettings& Settings) noexcept
{
    const StageBouncedLight& Source = Settings.m_BouncedLight;
    tp::gi::GiSettings Result;
    Result.m_Strength = Source.m_Strength;
    Result.m_SunScale = Source.m_Sun;
    Result.m_PointLightScale = Source.m_PointLights;
    Result.m_SpotLightScale = Source.m_SpotLights;
    Result.m_RectangleLightScale = Source.m_RectangleLights;
    std::copy_n(Source.m_SkyColor, std::size(Result.m_SkyColor), Result.m_SkyColor);
    Result.m_SkyIntensity = Source.m_SkyIntensity;
    Result.m_bSky = Source.m_bSky != 0;
    Result.m_ProbeDistance = Source.m_ProbeDistance;

    return Result;
}

static tp::effect_lib::Vector4 GetLight(const float (&Color)[4], float Intensity) noexcept
{
    return { tp::rs::ToLinear(Color[0]) * Intensity, tp::rs::ToLinear(Color[1]) * Intensity, tp::rs::ToLinear(Color[2]) * Intensity, 1.0f };
}

static tp::effect_lib::Vector4 GetLight(const ParticleLightSettings::Color& Color, float Intensity) noexcept
{
    const float Channels[] = { static_cast<float>(Color[0]) / kFullChannel, static_cast<float>(Color[1]) / kFullChannel,
                               static_cast<float>(Color[2]) / kFullChannel, 1.0f };

    return GetLight(Channels, Intensity);
}

tp::effect_lib::EffectLighting MakeParticleLighting(const StageSettings& Settings) noexcept
{
    using tp::effect_lib::EffectHarmonics;
    static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;

    const ParticleLightSettings& Source = Settings.m_ParticleLight;
    const tp::K_MATH::CVector SunWay = GetSunDirection(Settings.m_Sun);

    tp::effect_lib::EffectLighting Result;
    Result.m_SunWay = { SunWay.m_X, SunWay.m_Y, SunWay.m_Z, 0.0f };
    Result.m_SunColor = GetLight(Settings.m_Sun.m_Color, Settings.m_Sun.m_Intensity * Source.m_SunShare);

    if (!Source.m_bHasOwnLight)
    {
        Result.m_Ambient = EffectHarmonics::MakeConstant(GetLight(Settings.m_Sun.m_Color, Settings.m_SkyLight.m_SpecularIntensity));
        return Result;
    }

    Result.m_Ambient = EffectHarmonics::MakeConstant(GetLight(Source.m_AmbientColor, Source.m_AmbientIntensity));

    for (const ParticleLightSettings::Side& Side : Source.m_Sides)
    {
        // The z axis after a turn about x and then about y (0x140367330, read).
        const float X = Side.m_AngleX * kRadiansPerDegree;
        const float Y = Side.m_AngleY * kRadiansPerDegree;
        const tp::effect_lib::Vector4 ToLight = { std::sin(Y) * std::cos(X), -std::sin(X), std::cos(Y) * std::cos(X), 0.0f };
        Result.m_Ambient.Add(EffectHarmonics::MakeDirectional(ToLight, GetLight(Side.m_Color, Side.m_Intensity)));
    }

    return Result;
}
