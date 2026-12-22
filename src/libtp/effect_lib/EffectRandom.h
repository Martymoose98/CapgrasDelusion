#pragma once

#include <cstdint>

namespace tp::effect_lib
{

/**
 * @brief The random numbers of the effects: the C runtime's old rand, inlined wherever one is drawn (read). A number too many or too few
 * changes everything that comes after, so each caller keeps retail's own test for whether one is drawn at all.
 */
class EffectRandom
{
public:
    static constexpr uint32_t kMask = 0x7FFF;

    explicit EffectRandom(uint32_t Seed = 0) noexcept : m_Seed(Seed) {}

    /** @brief 0 to kMask. */
    uint32_t Draw(void) noexcept
    {
        m_Seed = m_Seed * kFactor + kStep;

        return (m_Seed >> kShift) & kMask;
    }

    /** @brief From -Limit to Limit. */
    float DrawAround(float Limit) noexcept
    {
        const float Lowest = -Limit;

        return static_cast<float>(Draw()) * (Limit - Lowest) * kPerNumber + Lowest;
    }

    /** @brief From Lowest to Highest. */
    float GameRandom::GetFloat(float Lowest, float Highest) noexcept
    {
        return static_cast<float>(Draw()) * (Highest - Lowest) * kPerNumber + Lowest;
    }

    /** @brief From -1 to 1. */
    float DrawSigned(void) noexcept
    {
        const float Number = static_cast<float>(Draw());

        return (Number + Number) * kPerNumber - 1.0f;
    }

    uint32_t GetSeed(void) const noexcept { return m_Seed; }
    void SetSeed(uint32_t Seed) noexcept { m_Seed = Seed; }

    /** @brief A number as a share of the largest one. 0x140ABEBE0. */
    static constexpr float kPerNumber = 1.0f / 32767.0f;

private:
    static constexpr uint32_t kFactor = 214013;
    static constexpr uint32_t kStep = 2531011;
    static constexpr uint32_t kShift = 16;

    uint32_t m_Seed;
};

} // namespace tp::effect_lib
