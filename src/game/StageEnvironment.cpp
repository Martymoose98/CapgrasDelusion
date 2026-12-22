#include "game/StageEnvironment.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>
#include <utility>

#include "capgras/ByteRange.h"
#include "libtp/xon/ResXon.h"

static constexpr uint32_t kStageCount = 76; // 0x1400713C0 (read)

/** @brief The payload of stage_base_environment.bxon: the records themselves. The type name and id are the file's. */
struct BaseEnvironmentSettings
{
    static constexpr uint32_t kTypeId = 0x0A5586F4;

    StageEnvironmentRecord m_Stages[kStageCount];
};

/** @brief The payload of the other two: a count and the records. The type names and ids are the files'. */
template <typename Record, uint32_t TypeId>
struct SettingTable
{
    static constexpr uint32_t kTypeId = TypeId;

    uint32_t m_Count;
    tp::fnd::RelPtr<Record> m_Records;

    const Record* Find(const capgras::ByteRange& Bytes, uint32_t Index) const noexcept
    {
        return Index < m_Count && Bytes.ContainsArray(m_Records.Get(), m_Count) ? m_Records.Get() + Index : nullptr;
    }
};

using BloomSettings = SettingTable<tp::gx::BloomSetting, 0x1E81A29C>;
using DisplayMapPreset = SettingTable<tp::gx::DisplayMapSetting, 0x861EC02D>;

static const tp::xon::ResXon* FindFile(const tp::fnd::SharedHandle<tp::res::ResourcePack>& Pack, const char* Name)
{
    return Pack && Pack->IsReady() ? dynamic_cast<const tp::xon::ResXon*>(Pack->Find(tp::fnd::HashTextPtr(Name))) : nullptr;
}

template <typename Table>
static auto FindRecord(const tp::xon::ResXon* File, uint32_t Index) -> decltype(std::declval<Table>().m_Records.Get())
{
    const Table* Records = File != nullptr ? File->GetPayload<Table>() : nullptr;

    return Records != nullptr ? Records->Find(capgras::ByteRange(File->GetHeader().data(), File->GetHeader().size()), Index) : nullptr;
}

tp::K_MATH::CVector GetSunDirection(const StageEnvironmentRecord& Stage) noexcept
{
    static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;

    const float Zenith = Stage.m_SunZenith * kRadiansPerDegree;
    const float Azimuth = Stage.m_SunAzimuth * kRadiansPerDegree;

    return { std::sin(Zenith) * std::cos(Azimuth), -std::cos(Zenith), std::sin(Zenith) * std::sin(Azimuth) };
}

tp::rs::SunLight GetSun(const StageEnvironmentRecord& Stage) noexcept
{
    static constexpr uint8_t kMaxCascades = tp::rs::kMaxCascades;

    tp::rs::SunLight Sun;
    std::copy_n(Stage.m_SunColor, std::size(Sun.m_Color), Sun.m_Color);
    Sun.m_Intensity = Stage.m_SunIntensity;
    Sun.m_Direction = GetSunDirection(Stage);

    tp::rs::SunShadowSettings& Shadows = Sun.m_Shadows;
    Shadows.m_CascadeCount = std::clamp<uint8_t>(static_cast<uint8_t>(Stage.m_LastShadowCascade + 1), 1, kMaxCascades);
    Shadows.m_SplitMode = static_cast<tp::rs::SunShadowSettings::SplitMode>(Stage.m_ShadowSplitMode);
    Shadows.m_SplitRatio = Stage.m_ShadowSplitRatio;
    std::copy(std::begin(Stage.m_ShadowConstantBias), std::end(Stage.m_ShadowConstantBias), Shadows.m_ConstantBias.begin());
    std::copy(std::begin(Stage.m_ShadowCameraBias), std::end(Stage.m_ShadowCameraBias), Shadows.m_CameraBias.begin());
    std::copy(std::begin(Stage.m_ShadowSplits), std::end(Stage.m_ShadowSplits), Shadows.m_Splits.begin());

    for (size_t Channel = 0; Channel < Shadows.m_Color.size(); ++Channel)
    {
        Shadows.m_Color[Channel] = std::clamp(Stage.m_ShadowColor[Channel], 0.0f, 1.0f);
    }

    Shadows.m_SlopeScaleBias = Stage.m_ShadowSlopeBias;
    Shadows.m_NormalOffsetScale = Stage.m_ShadowNormalOffset;
    Shadows.m_BlendBand = Stage.m_ShadowBlendBand;
    Shadows.m_FadeStart = Stage.m_ShadowFadeStart;
    Shadows.m_FadeEnd = Stage.m_ShadowFadeEnd;

    Sun.m_ShadowBlur.m_bIsSmooth = Stage.m_bSmoothShadows != 0;
    Sun.m_ShadowBlur.m_Sharpness = Stage.m_ShadowSharpness;

    return Sun;
}

const StageEnvironmentRecord* StageEnvironmentFiles::FindStage(StageId Stage) const
{
    const tp::xon::ResXon* File = FindFile(m_Pack, "stage_base_environment.bxon");
    const auto* Settings = File != nullptr ? File->GetPayload<BaseEnvironmentSettings>() : nullptr;

    return Settings != nullptr ? &Settings->m_Stages[static_cast<uint32_t>(Stage)] : nullptr;
}

const tp::gx::BloomSetting* StageEnvironmentFiles::FindBloomSetting(uint32_t Index) const
{
    return FindRecord<BloomSettings>(FindFile(m_Pack, "bloom_setting.bxon"), Index);
}

const tp::gx::DisplayMapSetting* StageEnvironmentFiles::FindDisplayMapSetting(uint32_t Index) const
{
    return FindRecord<DisplayMapPreset>(FindFile(m_Pack, "display_map_setting.bxon"), Index);
}
