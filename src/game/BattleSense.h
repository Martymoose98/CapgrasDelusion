#pragma once

#include "game/CActor.h"

class CActorVehicle;

/** @brief Between which two numbers the dice fall. */
struct Range
{
    float m_Least;
    float m_Most;

    float Draw(void) const noexcept;
};

/**
 * @brief What whoever fights asks before it decides what to do. In retail these are functions of their own, without a class; the name is
 * ours. All of it is on the ground: the height does not count.
 */
struct BattleSense
{
    /** @brief In which quarter round somebody another one is. The numbers are retail's. */
    enum class Quarter : int32_t
    {
        Ahead = 0,
        Behind = 1,
        Left = 2,
        Right = 3,
    };

    static constexpr float kPercent = 100.0f;

    /** @brief A throw of the dice, from 0 to 100. */
    static float DrawPercent(void) noexcept;

    /** @brief How likely somebody is to do what brings them nearer to a fight, in percent. */
    static float GetEagerness(const CActorVehicle& Who) noexcept;

    /** @brief 0x1402B2A80 (read). */
    static float GetDistance(const CActor& From, const CActor& To) noexcept;

    /** @brief How far one would have to turn to look at the other one; radians. 0x1402B2D00 (read at its caller). */
    static float GetAngleTo(const CActor& From, const CActor& To) noexcept;

    /** @brief 0x1402B1D10 with 0x1400E0910, and 0x1402B1E20 for a place (read). */
    static Quarter GetQuarter(const CActor& From, const tp::K_MATH::CVector& Place) noexcept;

    /** @brief 0x1402B27B0 with 0x1400E0AB0 (read), where the answer is 2 or 3 as in Quarter. */
    static bool IsToLeft(const CActor& From, const tp::K_MATH::CVector& Place) noexcept;

    /** @brief 0x1402B2400 with 0x1400E0A10 (read). */
    static bool IsBehind(const CActor& From, const tp::K_MATH::CVector& Place) noexcept;
};
