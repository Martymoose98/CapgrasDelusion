#include "game/GameRandom.h"

#include <cmath>

using tp::K_MATH::CVector;

static constexpr float kPartOfGreatest = 0.000030518509f; // 0x140ABEBE0: 1 / 32767

uint32_t GameRandom::m_State = kFirstState;

int32_t GameRandom::Get(void) noexcept
{
    static constexpr uint32_t kFactor = 214013;
    static constexpr uint32_t kSummand = 2531011;
    static constexpr uint32_t kDroppedBits = 16;

    m_State = m_State * kFactor + kSummand;

    return static_cast<int32_t>((m_State >> kDroppedBits) & kGreatest);
}

float GameRandom::GetShare(void) noexcept { return static_cast<float>(Get()) * kPartOfGreatest; }

float GameRandom::GetFloat(float Least, float Greatest) noexcept
{
    return static_cast<float>(Get()) * (Greatest - Least) * kPartOfGreatest + Least;
}

CVector GameRandom::GetDirection(void) noexcept
{
    static constexpr float kHalf = 0.5f;
    static constexpr float kPercentOfGreatest = 0.0030518509f; // 0x140ADED28
    static constexpr float kEvenChance = 50.0f;

    const auto GetPart = [](void)
    {
        const float Part = static_cast<float>(Get()) * kHalf * kPartOfGreatest + kHalf;

        return static_cast<float>(Get()) * kPercentOfGreatest <= kEvenChance ? -Part : Part;
    };

    CVector Way;
    Way.m_X = GetPart();
    Way.m_Y = GetPart();
    Way.m_Z = GetPart();

    return Way * (1.0f / sqrtf(Way.m_X * Way.m_X + Way.m_Y * Way.m_Y + Way.m_Z * Way.m_Z));
}
