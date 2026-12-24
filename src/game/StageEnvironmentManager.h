#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "game/StageEnvironment.h"
#include "libtp/effect_lib/EffectHarmonics.h"
#include "libtp/gi/RuntimeManager.h"
#include "libtp/gx/PfxSettings.h"
#include "libtp/gx/SceneExposure.h"
#include "libtp/rs/SceneLights.h"

/** @brief The light of a sky, as a stage or one of its areas sets it. */
struct SkyLightSettings
{
    float m_DiffuseIntensity = 0.0f;
    float m_SpecularIntensity = 0.0f;
    bool m_bHasReferenceEv = false;
    float m_ReferenceEv = 0.0f;
    const char* m_PackName = nullptr; // in the files of the stages
};

/** @brief The picture of the sky, as a stage or one of its areas sets it. The brightness is in the colours. */
struct SkySettings
{
    const char* m_PackName = nullptr; // in the files of the stages
    tp::K_MATH::CVector m_Scale = { 1.0f, 1.0f, 1.0f };
    tp::K_MATH::CVector m_Angles;
    float m_MultipliedColor[4] = {};
    float m_AddedColor[4] = {};
};

/** @brief StageParticleLight on its way through the settings, where its colours have a byte for each channel. */
struct ParticleLightSettings
{
    using Color = std::array<uint8_t, 4>;

    struct Side
    {
        Color m_Color = {};
        float m_Intensity = 0.0f;
        float m_AngleX = 0.0f; // degrees
        float m_AngleY = 0.0f;
    };

    Color m_AmbientColor = {};
    float m_AmbientIntensity = 0.0f;
    std::array<Side, StageParticleLight::kSideCount> m_Sides;
    float m_SunShare = 1.0f;
    bool m_bHasOwnLight = false;
};

/**
 * @brief What is set at one place of a stage. The part of retail's 2,720 bytes that is built; the rest are clouds, wind and the settings of
 * the post effects that are off in most stages.
 */
struct StageSettings
{
    StageSun m_Sun = {};
    SkyLightSettings m_SkyLight;
    SkyLightSettings m_SecondSkyLight;
    SkySettings m_Sky;
    tp::rs::CharacterLight m_CharacterLight;
    float m_NearClip = 0.1f; // 0x140361D10
    float m_FarClip = 1000.0f;
    float m_ManualEv = 15.0f;
    StageExposure m_Exposure = {};
    StageShadows m_Shadows = {};
    StageBouncedLight m_BouncedLight = { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, { 1.0f, 1.0f, 1.0f, 1.0f }, 1.0f, 10.0f }; // 0x140361D10
    tp::gx::DisplayMapSetting m_DisplayMap;
    tp::gx::ScreenGradientSetting m_Gradient;
    tp::gx::BloomSetting m_Bloom;
    tp::gx::SsaoSetting m_Ssao;
    tp::gx::SsrSetting m_Reflections;
    tp::gx::DofSetting m_Dof;
    tp::gx::ColorFilterSetting m_ColorFilter;
    tp::gx::ColorGradingSetting m_Grading;
    tp::gx::GradationMapSetting m_Gradation;
    tp::gx::LightStreakSetting m_LightStreak;
    tp::gx::LightShaftSetting m_LightShaft;
    tp::gx::HeatShimmerSetting m_HeatShimmer;
    const char* m_GradationMapName = nullptr; // the PACK of that one, in the files of the stages
    StageFogs m_Fogs = {};
    const char* m_CubemapFogName = nullptr; // the PACK of its picture, in the files of the stages

    // Of particles. An area could set these too; none says anything else than its stage (measured).
    float m_ParticleColor[4] = { 1.0f, 1.0f, 1.0f, 1.0f }; // with its brightness
    float m_ParticleFadeStart = 10000.0f;                  // 0x14006F820
    float m_ParticleFadeEnd = 50000.0f;

    ParticleLightSettings m_ParticleLight;
};

/**
 * @brief The surroundings of the stage that is there, and the way from those of one of its areas to those of another. In retail an object
 * at 0x14372A5D0 without type information; the name is ours.
 */
class StageEnvironmentManager
{
public:
    /** @brief Numbers of areas; 0 is the stage itself. */
    static constexpr uint32_t kNumberCount = 64;

    /** @brief Behind them, those of the areas that a scene brings. */
    static constexpr uint32_t kEventNumberCount = 64;

    static StageEnvironmentManager& GetInstance(void);

    /** @brief The files of all stages. Retail loads them once, for AppSceneEnvironmentManager. */
    void LoadFiles(void);
    bool IsLoading(void) const { return m_Files.IsLoading(); }

    /** @brief Lets go of the files and of the stage; before the resource manager ends. */
    void Finalize(void);

    /** @brief The surroundings of a map, with those of its areas. 0x140711460 (read). False without the files. */
    bool SetStageOfMap(const char* MapName);

    /**
     * @brief The areas of a scene, behind those of the map. What they do not say is as in the map's stage. 0x140362D60 with its last
     * argument (read). False when the scene has none.
     */
    bool AddEventStage(const char* EventName);

    /** @brief Those of any stage, without areas, which belong to a map. Ours, for looking at a map in another light. */
    bool SetStage(StageId Stage);

    /**
     * @brief The settings of a stage for every number: the stage's own, and over them what its areas change. 0x140362D60 (read).
     */
    void SetStage(const StageEnvironmentRecord& Stage, std::span<const StageAreaRecord> Areas, const StageSettingTables& Tables);

    /**
     * @brief Goes to the settings of an area, at once or within some seconds. 0x140367100 (read). False for a number there is not. When it
     * is at once and the picture is hidden, retail also resets the exposure (0x14042B3B0); here that is up to the caller.
     */
    bool ChangeTo(uint32_t Number, float Seconds);

    /**
     * @brief The number of a pattern for the weather that there is: the scripts keep it in a counter, and each has ten numbers of its own.
     * While the story wants it, all but one map are as with the next one (flags 301 and 310). In 0x140367290 (read).
     */
    static uint32_t AddWeather(uint32_t Pattern) noexcept;

    /** @brief The same as ChangeTo, for a pattern in that weather. 0x140367290 (read). */
    bool ChangeToPattern(uint32_t Pattern, float Seconds) { return ChangeTo(AddWeather(Pattern), Seconds); }

    /** @brief 0x1403674E0 (read): the numbers go along a straight line, the switches change at once. */
    void Update(float DeltaSeconds);

    bool HasStage(void) const noexcept { return !m_Numbers.empty(); }
    bool HasNumber(void) const noexcept { return m_Number != kNoNumber; }
    bool IsAt(uint32_t Number) const noexcept { return m_Number == Number; }
    uint32_t GetNumber(void) const noexcept { return m_Number; }
    const StageSettings& GetSettings(void) const noexcept { return m_Current; }

private:
    static constexpr uint32_t kNoNumber = UINT32_MAX;

    void ApplyAreas(uint32_t First, uint32_t Count, std::span<const StageAreaRecord> Areas, const StageSettingTables& Tables);

    StageEnvironmentFiles m_Files;
    StageSettings m_Base; // of the stage, before any area
    std::vector<StageSettings> m_Numbers;
    uint32_t m_Number = kNoNumber;
    StageSettings m_From;
    StageSettings m_To;
    StageSettings m_Current;
    float m_Seconds = 0.0f;
    float m_Passed = 0.0f;
};

/** @brief From the settings of a stage to those of the renderer. 0x14035A120 and 0x1403617D0 (read), then 0x1407EDD40 for the shadows. */
tp::rs::SunLight MakeSunLight(const StageSettings& Settings) noexcept;

/** @brief The light on lit particles. 0x1403F70E0 with 0x1403F63B0 (read). */
tp::effect_lib::EffectLighting MakeParticleLighting(const StageSettings& Settings) noexcept;
tp::gx::ExposureSettings MakeExposureSettings(const StageSettings& Settings) noexcept;
tp::gx::LuminanceMeasure MakeLuminanceMeasure(const StageSettings& Settings) noexcept; // 0x1407EDD40 (read)
tp::gi::GiSettings MakeGiSettings(const StageSettings& Settings) noexcept;             // 0x140081BE0 (read)
