#include "game/StageEnvironmentManager.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>

#include "capgras/Log.h"
#include "game/EnvironmentAreas.h"

// ---- What a stage and its areas set --------------------------------------------------------------------------------

static void SetClamped(float (&Target)[4], const float (&Source)[4]) noexcept
{
    std::transform(std::begin(Source), std::end(Source), Target, [](float Value) { return std::clamp(Value, 0.0f, 1.0f); });
}

static StageSettings MakeSettings(const StageEnvironmentRecord& Stage) noexcept
{
    StageSettings Result = { Stage.m_Sun,      Stage.m_CharacterLight, Stage.m_NearClip, Stage.m_FarClip,
                             Stage.m_ManualEv, Stage.m_Exposure,       Stage.m_Shadows };

    SetClamped(Result.m_Sun.m_Color, Stage.m_Sun.m_Color);
    SetClamped(Result.m_Shadows.m_Color, Stage.m_Shadows.m_Color);

    return Result;
}

/** @brief The switches of an area say which of its groups count. */
static void ApplyArea(StageSettings& Target, const StageAreaRecord& Area) noexcept
{
    const tp::rs::CharacterLight& Light = Area.m_CharacterLight;
    tp::rs::CharacterLight& TargetLight = Target.m_CharacterLight;

    if (Area.m_bHasSun != 0)
    {
        Target.m_Sun = Area.m_Sun;
        SetClamped(Target.m_Sun.m_Color, Area.m_Sun.m_Color);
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

    const std::span<const StageAreaRecord> Areas = m_Files.FindAreas(MapName);
    SetStage(*Record, Areas);
    capgras::Log("%s: surroundings %u, %zu records for its areas", MapName, static_cast<uint32_t>(Stage), Areas.size());

    return ChangeTo(EnvironmentAreas::kMapPattern, 0.0f);
}

bool StageEnvironmentManager::SetStage(StageId Stage)
{
    const StageEnvironmentRecord* Record = m_Files.FindStage(Stage);

    if (Record == nullptr)
    {
        return false;
    }

    SetStage(*Record, {});

    return ChangeTo(EnvironmentAreas::kMapPattern, 0.0f);
}

void StageEnvironmentManager::SetStage(const StageEnvironmentRecord& Stage, std::span<const StageAreaRecord> Areas)
{
    m_Numbers.assign(kNumberCount, MakeSettings(Stage));
    m_Number = kNoNumber;

    for (const StageAreaRecord& Area : Areas)
    {
        for (int32_t Index = 0; Index < Area.m_NumberCount; ++Index)
        {
            if (const uint32_t Number = Area.GetNumber(Index); Number < kNumberCount)
            {
                ApplyArea(m_Numbers[Number], Area);
            }
        }
    }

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

template <size_t Count>
static void Blend(float (&Target)[Count], const float (&From)[Count], const float (&To)[Count], float Share) noexcept
{
    std::transform(std::begin(From), std::end(From), std::begin(To), Target, [Share](float A, float B) { return Blend(A, B, Share); });
}

static StageSettings Blend(const StageSettings& From, const StageSettings& To, float Share) noexcept
{
    // What is not named below, the switches and whole numbers, is the target's from the start.
    StageSettings Result = To;

    Blend(Result.m_Sun.m_Color, From.m_Sun.m_Color, To.m_Sun.m_Color, Share);
    Result.m_Sun.m_Intensity = Blend(From.m_Sun.m_Intensity, To.m_Sun.m_Intensity, Share);
    Result.m_Sun.m_Zenith = Blend(From.m_Sun.m_Zenith, To.m_Sun.m_Zenith, Share);
    Result.m_Sun.m_Azimuth = Blend(From.m_Sun.m_Azimuth, To.m_Sun.m_Azimuth, Share);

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

    return Result;
}

bool StageEnvironmentManager::ChangeTo(uint32_t Number, float Seconds)
{
    if (Number >= m_Numbers.size())
    {
        return false;
    }

    m_From = m_Number != kNoNumber ? m_Current : m_Numbers[Number];
    m_To = m_Numbers[Number];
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
