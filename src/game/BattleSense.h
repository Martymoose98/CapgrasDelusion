#pragma once

#include <span>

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
        Nowhere = 6, // the answer of FindFreeSide when none is free
    };

    /** @brief What keeps somebody from going somewhere straight ahead. The numbers are retail's. */
    enum class Obstacle : int32_t
    {
        None = 0,
        Wall = 1,
        NoFloor = 2, // it would fall down there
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

    /** @brief 0x140195700 (read), but for actors that stand in the way. @param Direction of the length 1 */
    static Obstacle FindObstacle(CActorVehicle& Who, const tp::K_MATH::CVector& Direction, float Length);

    /** @brief The same on the way to somebody. 0x140195260 (read), which looks from the shins to the waist of the other one. */
    static Obstacle FindObstacle(CActorVehicle& Who, const CActor& Target, float Length);

    /** @brief A side to jump to from somebody ahead: back at first, or one of the other two. 0x140197BE0 (read). */
    static Quarter FindStepBack(CActorVehicle& Who, float Length);

    /** @brief A chance that comes once in so many seconds on average, asked for in every frame. 0x14013D9B0 (read). */
    static bool HappensWithin(float Seconds, float FrameSeconds) noexcept;

    /** @brief The first of these sides to which the way is free, or Nowhere. 0x140197A30 (read). */
    static Quarter FindFreeSide(CActorVehicle& Who, std::span<const Quarter> Sides, float Length);
};
