#include "game/StageWind.h"

#include <cmath>
#include <cstdint>

#include "game/GameRandom.h"
#include "game/WindAreaSettingMan.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CVector;

StageWind& StageWind::GetInstance(void)
{
    static StageWind s_Instance;

    return s_Instance;
}

/** @brief From 0 to 100, both included. */
static float GetPercent(void) noexcept
{
    static constexpr float kPercentOfGreatest = 0.0030518509f; // 0x140ADED28

    return static_cast<float>(GameRandom::Get()) * kPercentOfGreatest;
}

/** @brief How strong the wind is from now on, against that of the area: seldom hardly any or much, else about the same. */
static float GetGust(void) noexcept
{
    static constexpr float kOftenPercent = 70.0f;
    static constexpr float kWeakPercent = 50.0f;

    if (GetPercent() <= kOftenPercent)
    {
        return GameRandom::GetFloat(0.6f, 1.4f);
    }

    return GetPercent() > kWeakPercent ? GameRandom::GetFloat(5.0f, 8.0f) : GameRandom::GetFloat(0.05f, 0.15f);
}

void StageWind::Update(float Seconds) noexcept
{
    static constexpr float kSecondsBetweenGusts = 30.0f;
    static constexpr float kPercent = 100.0f;
    static constexpr float kUnevenness = 0.4f; // 0x140AD78F0
    static constexpr float kLeast = 0.2f;
    static constexpr float kGreatest = 1.8f;

    if (Seconds <= 0.0f)
    {
        return;
    }

    const auto FramesBetweenGusts = static_cast<int32_t>(1.0f / Seconds * kSecondsBetweenGusts);

    if (1.0f / static_cast<float>(FramesBetweenGusts) * kPercent >= GetPercent())
    {
        m_Gust = GetGust();
    }

    const snow::WindAreaSettingMan& Area = snow::WindAreaSettingMan::GetInstance();
    const CVector Direction = tp::K_MATH::Normalize(GameRandom::GetDirection() * kUnevenness + Area.GetDirection());
    const float Part = GameRandom::GetFloat(kLeast, kGreatest) * m_Gust;

    m_Wind = Direction * ((Part + Part) * Area.GetStrength());
}

CVector StageWind::GetWindAt(const CVector& /*Place*/) const noexcept
{
    static constexpr float kPartThatBonesFeel = 0.02f; // 0x140B8F0D0

    return m_Wind * kPartThatBonesFeel;
}
