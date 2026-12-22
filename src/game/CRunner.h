#pragma once

#include <cstdint>

#include "libtp/math/KMath.h"
#include "libtp/mot/Damping.h"

class CActorVehicle;

/** @brief How fast an actor is, by its class: a row of the table at 0x14110AC40 (measured: 142 rows). Metres and radians a second. */
struct RunnerSpeeds
{
    float m_Walk = 0.0f; // +0x04
    float m_Run = 0.0f;  // +0x08
    float m_Turn = 0.0f; // +0x0C
    float m_Lean = 0.0f; // +0x10, how far it leans into a curve at most, in radians
};

/**
 * @brief Takes a person or an enemy along and turns them, by the way that is in their motion or at a speed of its own. Class name from RTTI
 * (vtable 0x140B5EF98). Who flies turns in all directions, the others only on the ground. Not built: leaning by how far there still is to
 * turn (the first part of 0x1402A91E0), and standing at right angles to a slope.
 */
class CRunner
{
public:
    explicit CRunner(CActorVehicle& Owner) noexcept;

    /** @brief 0x1402A9C10 (read). */
    void SetSpeeds(const RunnerSpeeds& Speeds) noexcept { m_Speeds = Speeds; }
    const RunnerSpeeds& GetSpeeds(void) const noexcept { return m_Speeds; }

    // Going. A rate is a part of the speed; with Now it is there at once, else it is come to.

    /** @brief 0x1402A9D90 (read). */
    void Stand(bool Now) noexcept;

    /** @brief The way that is in the motion. 0x1402A9CE0 (read). */
    void GoByMotion(float Rate, bool Now) noexcept;

    /** @brief Straight ahead at the speed for walking, or for running. 0x1402A9DB0 (read). */
    void GoAhead(bool Runs, float Rate, bool Now) noexcept;

    /** @brief 0x1402A9D70 (read). */
    void SetGoRate(float Rate, bool Now) noexcept;

    // Turning.

    /** @brief 0x1402A9E70 (read). */
    void StopTurning(void) noexcept { m_Turning = Turning::No; }

    /** @brief Until it looks that way. 0x1402A9C40 (read). */
    void TurnTo(const tp::K_MATH::CVector& Direction, float Rate, bool Now) noexcept;

    /**
     * @brief Round and round, and leaning into it. 0x1402A9DF0 (read).
     * @param Lean from -1 to 1, a part of how far it can lean and of how fast it can turn; above 0 to the right
     */
    void TurnRound(float Lean, float Rate) noexcept;

    /** @brief By how much it leans now, in radians about the axis ahead. In 0x1402A91E0 (read). */
    float GetLeanAngle(void) const noexcept { return m_Speeds.m_Lean * m_Lean.m_Value; }

    /** @brief Another direction, all else as it is: +0x50, which the steerings write to. */
    void SetWanted(const tp::K_MATH::CVector& Direction) noexcept { m_Wanted = Direction; }

    /** @brief 0x1402A9E50 (read). */
    void SetTurnRate(float Rate, bool Now) noexcept;

    /** @brief How fast the motions play. 0x1402A9CC0 and 0x1402A8E80 (read). */
    void SetMotionSpeed(float Speed, bool Now) noexcept;
    float GetMotionSpeed(void) const noexcept { return m_MotionSpeed.m_Value; }

    /** @brief 1: takes the way out of the motion. 0x1402A8880 with 0x1402A6DF0 (read). */
    void Execute(void);

    /** @brief 2: turns, then goes at its own speed. 0x1402AA1B0 (read). */
    void LastUpdate(float Seconds);

    /** @brief One step from one angle to another, the shorter way round. For a direction on the ground, what 0x1402A91E0 does (read). */
    static float StepAngle(float Yaw, float Wanted, float Step) noexcept;

    /** @brief One step from one direction to another, for who flies. The middle of 0x1402A91E0 (read). Both have the length 1. */
    static tp::K_MATH::CVector StepDirection(const tp::K_MATH::CVector& From, const tp::K_MATH::CVector& To, float Step) noexcept;

private:
    /** @brief Retail's numbers. 2, a direction of its own, is not built. */
    enum class Going : int32_t
    {
        No = 0,
        Ahead = 1,
        ByMotion = 3,
    };

    /** @brief Retail's numbers again. 2 and 4 are not built. */
    enum class Turning : int32_t
    {
        No = 0,
        To = 1,
        Round = 3,
    };

    void Turn(const tp::K_MATH::CVector& Ahead, float Seconds);

    CActorVehicle& m_Owner;                // +0x08
    Going m_Going = Going::No;             // +0x10
    Turning m_Turning = Turning::No;       // +0x14
    tp::K_MATH::CVector m_Wanted;          // +0x50
    bool m_bRuns = false;                  // +0x74
    tp::mot::CDampNo<float> m_GoRate;      // +0x98
    tp::mot::CDampNo<float> m_TurnRate;    // +0xC0
    tp::mot::CDampNo<float> m_Lean;        // +0xE8
    tp::mot::CDampNo<float> m_MotionSpeed; // +0x110
    RunnerSpeeds m_Speeds;                 // +0x138
};
