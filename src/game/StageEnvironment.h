#pragma once

#include <cstddef>
#include <cstdint>

#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/KawaseBloomPass.h"
#include "libtp/math/KMath.h"
#include "libtp/rs/SceneLights.h"

/** @brief The stages in the order of the executable's table of names, 0x1413060E0 (read). Only the title so far; there are 76. */
enum class StageId : uint32_t
{
    Title = 1, // "TITLE"
};

/**
 * @brief The surroundings of a stage: a record of stage_base_environment.bxon, whose type is BaseEnvironmentSettings. The fields are named
 * after what 0x140362D60 and 0x14035A120 do with them (read); the rest is not taken apart (docs/title_scene.md).
 */
struct StageEnvironmentRecord
{
    uint32_t m_Unknown0;
    float m_SunColor[4];
    float m_SunIntensity;    // lux
    float m_SunZenith;       // degrees between straight up and the sun
    float m_SunAzimuth;      // degrees round the vertical
    uint8_t m_Unknown20[196];
    float m_ManualEv;
    uint8_t m_Unknown1[84];
    uint32_t m_BloomIndex;
    uint8_t m_Unknown2[44];
    uint8_t m_bAutomaticExposure;
    uint8_t m_Unknown3[31];
    uint32_t m_DisplayMapIndex;
    uint8_t m_Unknown4[80];
    float m_ReflectionIntensity; // of what the screen space reflections find: cb_intensity of ssr_composite_p
    uint8_t m_bReflections;
    uint8_t m_Unknown485[47];
    float m_ShadowColor[4]; // +532, 0x214
    float m_ShadowConstantBias[4];
    float m_ShadowSlopeBias;
    float m_ShadowSplitRatio;
    float m_ShadowNormalOffset;
    float m_ShadowSplits[4]; // metres; counts in split mode 1
    float m_ShadowSharpness; // of the smoothing
    float m_ShadowBlendBand;
    float m_ShadowCameraBias[4];
    uint8_t m_LastShadowCascade; // so 2 for three of them
    uint8_t m_ShadowSplitMode;
    uint8_t m_bSmoothShadows;
    uint8_t m_Unknown619;
    float m_ShadowFadeStart; // that these two are the limits is inferred
    float m_ShadowFadeEnd;
    uint8_t m_Unknown628[828];
};

static_assert(offsetof(StageEnvironmentRecord, m_SunIntensity) == 20);
static_assert(offsetof(StageEnvironmentRecord, m_ManualEv) == 228);
static_assert(offsetof(StageEnvironmentRecord, m_BloomIndex) == 316);
static_assert(offsetof(StageEnvironmentRecord, m_bAutomaticExposure) == 364);
static_assert(offsetof(StageEnvironmentRecord, m_DisplayMapIndex) == 396);
static_assert(offsetof(StageEnvironmentRecord, m_ReflectionIntensity) == 480);
static_assert(offsetof(StageEnvironmentRecord, m_bReflections) == 484);
static_assert(offsetof(StageEnvironmentRecord, m_ShadowColor) == 532);
static_assert(offsetof(StageEnvironmentRecord, m_ShadowFadeEnd) == 624);
static_assert(sizeof(StageEnvironmentRecord) == 1456);

/** @brief The way the sun's light goes. AppSceneEnvironmentManager, 0x140072670 (read). */
tp::K_MATH::CVector GetSunDirection(const StageEnvironmentRecord& Stage) noexcept;

/** @brief A stage's sun with its shadows. The settings go through 0x140362D60, 0x1403617D0 and 0x1407EDD40 (read). */
tp::rs::SunLight GetSun(const StageEnvironmentRecord& Stage) noexcept;

/** @brief Which curve pfx_displaymap_p applies. The numbers are read from 0x140900090, the names from the shaders' code. */
enum class DisplayMapKind : uint8_t
{
    None = 0, // what is brighter than 1 is cut off
    GranTurismo = 1,
    Inui = 2,
    Unknown3 = 3,
};

/** @brief A record of display_map_setting.bxon. */
struct DisplayMapSetting
{
    float m_Unknown0[2];
    DisplayMapKind m_Kind;
    uint8_t m_Unknown1[71];
};

static_assert(sizeof(DisplayMapSetting) == 80);

/** @brief The parameter files of the stages' surroundings. What retail calls the object that holds them is not known; the name is ours. */
class StageEnvironmentFiles
{
public:
    void Load(void) { m_Pack = tp::fwk::ResourceManager::GetInstance().Load("param/common/environment_common_param"); }
    void Finalize(void) { m_Pack = {}; }
    bool IsLoading(void) const { return m_Pack && m_Pack->IsLoading(); }

    /** @brief The record of a stage, or null without the file. 0x1400713C0 (read), which takes the stage's name. */
    const StageEnvironmentRecord* FindStage(StageId Stage) const;

    /** @brief A record, or null without the file or behind its end. 0x140071460 and 0x140071830 (read). */
    const tp::gx::BloomSetting* FindBloomSetting(uint32_t Index) const;
    const DisplayMapSetting* FindDisplayMapSetting(uint32_t Index) const;

private:
    template <typename Table>
    const Table* FindTable(const char* FileName) const;

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack;
};
