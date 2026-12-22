#include "game/WindAreaSettingMan.h"

#include <algorithm>
#include <numbers>
#include <string>

#include "capgras/ByteRange.h"
#include "game/AssetManager.h"
#include "game/StageEnvironment.h"
#include "libtp/xon/ResXon.h"

using tp::K_MATH::CVector;

namespace snow
{

static constexpr const char* kParamPack = "param/common/wind_param"; // 0x1412FE4D8
static constexpr const char* kFileEnding = "_wind.bxon";

std::span<const WindAreaRecord> WindEnvironmentSettings::Get(std::span<const uint8_t> File) const noexcept
{
    const capgras::ByteRange Bytes(File.data(), File.size());

    if (m_Count <= 0 || !Bytes.ContainsArray(m_Areas.Get(), static_cast<uint32_t>(m_Count)))
    {
        return {};
    }

    const std::span<const WindAreaRecord> Areas(m_Areas.Get(), static_cast<size_t>(m_Count));
    const auto IsWhole = [&Bytes](const WindAreaRecord& Area)
    {
        return Area.m_NumberCount >= 0 &&
               Bytes.ContainsArray(Area.m_Numbers.Get(), WindAreaRecord::kDigitCount * static_cast<uint32_t>(Area.m_NumberCount));
    };

    return std::all_of(Areas.begin(), Areas.end(), IsWhole) ? Areas : std::span<const WindAreaRecord>();
}

WindAreaSettingMan& WindAreaSettingMan::GetInstance(void)
{
    static WindAreaSettingMan s_Instance;

    return s_Instance;
}

void WindAreaSettingMan::LoadFiles(void)
{
    if (!m_Files)
    {
        m_Files = AssetManager::GetInstance().Load(AssetManager::Owner::Always, kParamPack);
    }
}

void WindAreaSettingMan::Finalize(void) noexcept
{
    SetStage({});
    m_Files = {};
}

std::span<const WindAreaRecord> WindAreaSettingMan::FindAreas(const char* StageName) const
{
    const std::string Name = std::string(StageName) + kFileEnding;
    const auto* const pFile =
        m_Files && m_Files->IsReady() ? dynamic_cast<const tp::xon::ResXon*>(m_Files->Find(tp::fnd::HashTextPtr(Name.c_str()))) : nullptr;
    const auto* const pSettings = pFile != nullptr ? pFile->GetPayload<WindEnvironmentSettings>() : nullptr;

    return pSettings != nullptr ? pSettings->Get(pFile->GetHeader()) : std::span<const WindAreaRecord>();
}

bool WindAreaSettingMan::SetStageOfMap(const char* MapName)
{
    const std::span<const WindAreaRecord> Areas = FindAreas(MakeStageName(MapName).c_str());
    SetStage(Areas);

    return ChangeTo(0, 0.0f) && !Areas.empty();
}

bool WindAreaSettingMan::AddEventStage(const char* EventName)
{
    const std::span<const WindAreaRecord> Areas = FindAreas(EventName);

    if (m_NumberCount == 0)
    {
        return false;
    }

    m_NumberCount = kNumberCount + kEventNumberCount;
    SetWinds(kNumberCount, kEventNumberCount, Areas);

    return !Areas.empty();
}

void WindAreaSettingMan::SetStage(std::span<const WindAreaRecord> Areas) noexcept
{
    m_Now = m_From = {};
    m_NumberCount = kNumberCount;
    m_Seconds = m_Passed = 0.0f;
    m_Number = kNoNumber;
    SetWinds(0, kNumberCount, Areas);
}

/** @brief Those of a map, or of a scene behind them. */
void WindAreaSettingMan::SetWinds(uint32_t First, uint32_t Count, std::span<const WindAreaRecord> Areas) noexcept
{
    static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f; // 0x140D4F034
    static constexpr uint32_t kDecimal = 10;

    std::fill_n(m_Winds.begin() + First, Count, Wind());

    for (const WindAreaRecord& Area : Areas)
    {
        for (int32_t Index = 0; Index < Area.m_NumberCount; ++Index)
        {
            const uint8_t* const pDigits = Area.m_Numbers.Get() + WindAreaRecord::kDigitCount * static_cast<ptrdiff_t>(Index);
            const uint32_t Number = pDigits[0] + kDecimal * pDigits[1];

            if (Number < Count)
            {
                m_Winds[First + Number] = { { Area.m_AngleX * kRadiansPerDegree, Area.m_AngleY * kRadiansPerDegree, 0.0f },
                                            Area.m_Strength };
            }
        }
    }
}

bool WindAreaSettingMan::ChangeTo(uint32_t Number, float Seconds) noexcept
{
    if (Number >= m_NumberCount)
    {
        return false;
    }

    m_To = m_Winds[Number];
    m_From = m_Number < 0 ? m_To : m_Now;
    m_Number = static_cast<int32_t>(Number);
    m_Seconds = Seconds;
    m_Passed = 0.0f;

    if (Seconds <= 0.0f)
    {
        m_Now = m_To;
    }

    return true;
}

void WindAreaSettingMan::Update(float Seconds) noexcept
{
    if (m_NumberCount == 0)
    {
        m_Now.m_Strength = 0.0f;
        return;
    }

    float Passed = 1.0f;

    if (m_Seconds > 0.0f && m_Passed < m_Seconds)
    {
        m_Passed += Seconds;
        Passed = std::clamp(m_Passed / m_Seconds, 0.0f, 1.0f);
    }

    // Retail takes the angles for the next start, but not the strength: that goes along a straight line, and they run ahead of it.
    m_From.m_Angles = m_From.m_Angles + (m_To.m_Angles - m_From.m_Angles) * Passed;
    m_Now.m_Angles = m_From.m_Angles;
    m_Now.m_Strength = (m_To.m_Strength - m_From.m_Strength) * Passed + m_From.m_Strength;
}

CVector WindAreaSettingMan::GetDirection(void) const noexcept
{
    static constexpr int32_t kAxisZ = 2;

    return (tp::K_MATH::MakeRotationY(m_Now.m_Angles.m_Y) * tp::K_MATH::MakeRotationX(m_Now.m_Angles.m_X)).GetColumn(kAxisZ);
}

} // namespace snow
