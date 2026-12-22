#pragma once

#include <cstdint>

static constexpr int32_t kHighestCaviaRandom = 0x7FFF;

/**
 * @brief The next number of Cavia's part of the game, from 0 to the highest: the generator of Microsoft's C runtime, with its state at
 * 0x141209220. The scripts and what they put into a map share it.
 */
inline int32_t GetCaviaRandom(void) noexcept
{
    static constexpr uint32_t kFactor = 0x343FD;
    static constexpr uint32_t kSummand = 0x269EC3;
    static constexpr uint32_t kLowBits = 16;
    static uint32_t s_State = 1;
    s_State = s_State * kFactor + kSummand;

    return static_cast<int32_t>(s_State >> kLowBits) & kHighestCaviaRandom;
}

/** @brief A number between two others, both of them included. Inlined everywhere in retail. */
inline float DrawBetween(float Least, float Most) noexcept
{
    return Least + (Most - Least) * static_cast<float>(GetCaviaRandom()) / static_cast<float>(kHighestCaviaRandom);
}
