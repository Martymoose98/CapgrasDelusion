#include "game/StageEnvironment.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <numbers>
#include <string>
#include <utility>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "libtp/xon/ResXon.h"

static constexpr uint32_t kStageCount = 76; // 0x1400713C0 (read)

/** @brief The hashes of the stages' names, in their order. Ours: retail compares the names themselves. */
static constexpr std::array<uint32_t, kStageCount> kStageNameHashes = {
    0x91A9CF3B, 0x88772C8D, 0x69A47F49, 0x69A47F4A, 0x69A47F4B, 0x69A47F4C, 0x69A47F4D, 0x69A47F4E, 0x69A47F4F, 0x69A47F40, 0x69A47F41,
    0x22852421, 0x22852422, 0x22852423, 0x59B30FEC, 0xE1868B2F, 0xDF8687C9, 0x1D68B5CC, 0x29D27A23, 0xBB5B34D6, 0xB138DD25, 0xB138DD26,
    0x029D21CA, 0x668F89E5, 0xBFCFD0F0, 0x912D5AC3, 0x912D5AC0, 0x43ADBCC1, 0xF647DEFC, 0xF647DEFF, 0x8D8E360F, 0xE30595FD, 0xE30595FE,
    0xE30595FF, 0xE30595F8, 0xE405976F, 0x585B75A9, 0xE49D3B51, 0xE49D3B52, 0xE49D3B53, 0xE49D3B54, 0xE59D3CC3, 0x13D47E1C, 0x13D47E1F,
    0xC10E23D9, 0xC10E23DA, 0x77AC77C3, 0x75AC74FD, 0x8A6F9C01, 0x8C6F9F67, 0xCF9AD48F, 0x262A6C48, 0x47451763, 0xF3E142AE, 0x8AA6EDA1,
    0x8F20521B, 0x8F1E138C, 0xCF1C39B5, 0xCF19FB1E, 0x76709F54, 0xC903F22F, 0x2BF43C1A, 0xA804A6FD, 0xC3DF22B0, 0x175F732E, 0xFEEC6592,
    0x78C05C5D, 0x1AC460FE, 0x1AC460FD, 0x1AC460FC, 0xA8FDCE66, 0x6229F147, 0xDEEBD263, 0xDEEBD260, 0xDEEBD261, 0xDEEBD266,
};

/** @brief The payload of stage_base_environment.bxon: the records themselves. The type name and id are the file's. */
struct BaseEnvironmentSettings
{
    static constexpr uint32_t kTypeId = 0x0A5586F4;

    StageEnvironmentRecord m_Stages[kStageCount];
};

/** @brief The payload of the others: a count and the records. The type names and ids are the files'. */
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
using SSAOSettings = SettingTable<tp::gx::SsaoSetting, 0x31E016CC>;
using ColorGradingPresets = SettingTable<ColorGradingPreset, 0x55BAACB2>;
using GradationMapSettings = SettingTable<GradationMapRecord, 0x0C2EDBD9>;
using LightShaftSettings = SettingTable<tp::gx::LightShaftSetting, 0xB0F0DDCF>;
using LightStreakSettings = SettingTable<tp::gx::LightStreakSetting, 0x9E0844E8>;
using ExEnvironmentSettings = SettingTable<StageAreaRecord, 0xB1ABDF2E>;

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

static std::string MakeStageName(const char* MapName)
{
    std::string Name = MapName;
    std::transform(Name.begin(), Name.end(), Name.begin(), [](unsigned char Letter) { return static_cast<char>(std::toupper(Letter)); });

    return Name;
}

StageId FindStageOfMap(const char* MapName)
{
    const uint32_t Hash = tp::fnd::HashText(MakeStageName(MapName).c_str());
    const auto Found = std::find(kStageNameHashes.begin(), kStageNameHashes.end(), Hash);

    return Found != kStageNameHashes.end() ? static_cast<StageId>(Found - kStageNameHashes.begin()) : StageId::None;
}

uint32_t StageAreaRecord::GetNumber(int32_t Index) const noexcept
{
    static constexpr uint32_t kDecimal = 10;

    const uint8_t* Digits = m_Numbers.Get() + kDigitCount * static_cast<ptrdiff_t>(Index);

    return Digits[0] + kDecimal * Digits[1];
}

tp::K_MATH::CVector GetSunDirection(const StageSun& Sun) noexcept
{
    static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;

    const float Zenith = Sun.m_Zenith * kRadiansPerDegree;
    const float Azimuth = Sun.m_Azimuth * kRadiansPerDegree;

    return { std::sin(Zenith) * std::cos(Azimuth), -std::cos(Zenith), std::sin(Zenith) * std::sin(Azimuth) };
}

const StageEnvironmentRecord* StageEnvironmentFiles::FindStage(StageId Stage) const
{
    const tp::xon::ResXon* File = FindFile(m_Pack, "stage_base_environment.bxon");
    const auto* Settings = File != nullptr ? File->GetPayload<BaseEnvironmentSettings>() : nullptr;

    const auto Index = static_cast<uint32_t>(Stage);

    return Settings != nullptr && Index < kStageCount ? &Settings->m_Stages[Index] : nullptr;
}

std::span<const StageAreaRecord> StageEnvironmentFiles::FindAreas(const char* MapName) const
{
    const tp::xon::ResXon* File = FindFile(m_Pack, (MakeStageName(MapName) + "_env.bxon").c_str());
    const auto* Areas = File != nullptr ? File->GetPayload<ExEnvironmentSettings>() : nullptr;

    if (Areas == nullptr || Areas->m_Count == 0)
    {
        return {};
    }

    const capgras::ByteRange Bytes(File->GetHeader().data(), File->GetHeader().size());
    const StageAreaRecord* First = Areas->Find(Bytes, 0);
    const auto IsWhole = [&Bytes](const StageAreaRecord& Area)
    {
        return Area.m_NumberCount >= 0 &&
               Bytes.ContainsArray(Area.m_Numbers.Get(), StageAreaRecord::kDigitCount * static_cast<uint32_t>(Area.m_NumberCount));
    };

    if (First == nullptr || !std::all_of(First, First + Areas->m_Count, IsWhole))
    {
        capgras::Log("%s: the areas of its stage are damaged", MapName);
        return {};
    }

    return { First, Areas->m_Count };
}

const tp::gx::BloomSetting* StageEnvironmentFiles::FindBloomSetting(uint32_t Index) const
{
    return FindRecord<BloomSettings>(FindFile(m_Pack, "bloom_setting.bxon"), Index);
}

/** @brief All records of a file; empty when it is not there or a record is beyond its end. */
template <typename Table>
static auto GetRecords(const tp::xon::ResXon* File)
{
    const auto* First = FindRecord<Table>(File, 0);

    return First != nullptr ? std::span(First, File->GetPayload<Table>()->m_Count) : std::span(First, 0);
}

/** @brief The same for the curves, whose points lie behind the records: empty, with a line in the log, when some of them are missing. */
static std::span<const ColorGradingPreset> GetGradings(const tp::xon::ResXon* File)
{
    const std::span<const ColorGradingPreset> Presets = GetRecords<ColorGradingPresets>(File);

    const auto IsWhole = [File](const tp::K_MATH::KeyCurve& Curve)
    {
        const capgras::ByteRange Bytes(File->GetHeader().data(), File->GetHeader().size());

        return Curve.m_KeyCount == 0 || (Curve.m_KeyCount > 0 && Curve.m_bIsInFile != 0 &&
                                         Bytes.ContainsArray(Curve.m_Keys.Get(), static_cast<uint32_t>(Curve.m_KeyCount)));
    };
    const auto IsPresetWhole = [&IsWhole](const ColorGradingPreset& Preset)
    { return IsWhole(Preset.m_Master) && std::all_of(std::begin(Preset.m_Colors), std::end(Preset.m_Colors), IsWhole); };

    if (!std::all_of(Presets.begin(), Presets.end(), IsPresetWhole))
    {
        capgras::Log("color_grading_setting.bxon is damaged");
        return {};
    }

    return Presets;
}

StageSettingTables StageEnvironmentFiles::GetTables(void) const
{
    return { GetRecords<DisplayMapPreset>(FindFile(m_Pack, "display_map_setting.bxon")),
             GetRecords<BloomSettings>(FindFile(m_Pack, "bloom_setting.bxon")),
             GetRecords<SSAOSettings>(FindFile(m_Pack, "ssao_setting.bxon")),
             GetGradings(FindFile(m_Pack, "color_grading_setting.bxon")),
             GetRecords<GradationMapSettings>(FindFile(m_Pack, "gradation_map_setting.bxon")),
             GetRecords<LightStreakSettings>(FindFile(m_Pack, "light_streak_setting.bxon")),
             GetRecords<LightShaftSettings>(FindFile(m_Pack, "light_shaft_setting.bxon")) };
}

const tp::gx::DisplayMapSetting* StageEnvironmentFiles::FindDisplayMapSetting(uint32_t Index) const
{
    return FindRecord<DisplayMapPreset>(FindFile(m_Pack, "display_map_setting.bxon"), Index);
}
