#pragma once

#include <cstdint>

#include "libtp/math/KMath.h"

/**
 * @brief The older engine's chance: one row of numbers for the whole game, the generator of Microsoft's C library with a state of its own
 * (0x141209220, read). It begins with 1, and nothing ever sets it: 974 functions draw from it (measured), so what comes when hangs on all
 * that happens before. The name is ours.
 */
class GameRandom
{
public:
    static constexpr int32_t kGreatest = 0x7FFF;

    /** @brief From 0 to kGreatest. Inlined wherever it is used. */
    static int32_t Get(void) noexcept;

    /** @brief The next one as a part of the greatest, from 0 to 1. */
    static float GetShare(void) noexcept;

    /** @brief From Least to Greatest, both of them included. */
    static float GetFloat(float Least, float Greatest) noexcept;

    /** @brief A direction of length 1, never near one of the axes. 0x1403CC450 (read). */
    static tp::K_MATH::CVector GetDirection(void) noexcept;

private:
    static constexpr uint32_t kFirstState = 1;

    static uint32_t m_State;
};
