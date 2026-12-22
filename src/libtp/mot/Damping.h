#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <type_traits>

#include "libtp/math/KMath.h"

namespace tp::mot
{

/** @brief The length of what lies between a value and its goal, for the two types that the game brings to a goal like this. */
inline float GetDistance(float Way) noexcept { return fabsf(Way); }
inline float GetDistance(const K_MATH::CVector& Way) noexcept { return sqrtf(Way.m_X * Way.m_X + Way.m_Y * Way.m_Y + Way.m_Z * Way.m_Z); }

/**
 * @brief A value that goes a share of the way to its goal in each step, not less than m_MinStep and not more than m_MaxStep. Class name
 * from RTTI: CDampNo<K_MATH::CVector> (vtable 0x140AE36B0, step 0x140044950, read) and CDampNo<float> (0x140AE1BF8, step 0x14010FCB0, read).
 * Retail strings them on lists that step them all (0x1403FBF50); ours are stepped by whoever has them.
 * @tparam ByWay as CDampNo<math::Vec3> has it (0x140647AB0, read), which is the other vector's twin but for a slip: with a smallest or a
 * largest step it multiplies the whole way by the step, not its direction. A short way takes longer, a long one goes too far.
 */
template <typename T, bool ByWay = false>
class CDampNo
{
public:
    static constexpr float kNoLimit = 1.0e9f;

    CDampNo(void) = default;
    explicit CDampNo(float Rate) noexcept : m_Rate(Rate) {}

    /** @brief Frames of 1/60 s. */
    void Step(float Frames) noexcept
    {
        if (m_Rate >= 1.0f)
        {
            m_Value = m_Goal;
            return;
        }

        const float Share = std::min(Frames * m_Rate, 1.0f);

        if (m_MinStep <= 0.0f && m_MaxStep >= kNoLimit)
        {
            m_Value = m_Value + (m_Goal - m_Value) * Share;
            return;
        }

        const T Way = m_Goal - m_Value;
        const float Distance = GetDistance(Way);

        if (Distance > 0.0f)
        {
            const float Step = std::min(std::max(Share * Distance, m_MinStep * Frames), m_MaxStep * Frames);

            if constexpr (std::is_same_v<T, float>)
            {
                m_Value += Step >= Distance ? Way : copysignf(Step, Way);
            }
            else
            {
                m_Value = Step >= Distance ? m_Goal : m_Value + Way * (ByWay ? Step : Step / Distance);
            }
        }
    }

    T m_Value = {};             // +0x10, after the vtable and the next one of the list
    T m_Goal = {};              // +0x20
    float m_Rate = 0.0f;        // +0x30
    float m_MinStep = 0.0f;     // +0x34
    float m_MaxStep = kNoLimit; // +0x38
};

/** @brief The way between two angles, the shorter one round, with a half turn as retail has it here: 0x140133EA0 (read). */
inline float GetShorterWay(float Way) noexcept
{
    static constexpr float kHalfTurn = 3.141592f;
    static constexpr float kTurn = 2.0f * kHalfTurn;

    return fabsf(Way) < kHalfTurn ? Way : Way > 0.0f ? Way - kTurn : Way + kTurn;
}

/** @brief The same for an angle, which goes the shorter way round. Class name from RTTI (vtable 0x140AE7D48, step 0x140136570, read). */
class CDampRad
{
public:
    /** @brief Frames of 1/60 s. */
    void Step(float Frames) noexcept
    {
        if (m_Rate >= 1.0f)
        {
            m_Value = Wrap(m_Goal);
            return;
        }

        const float Way = GetShorterWay(m_Goal - m_Value);
        const float Share = std::min(Frames * m_Rate, 1.0f);
        const float Step = std::min(std::max(Share * fabsf(Way), m_MinStep * Frames), m_MaxStep * Frames);
        m_Value = Wrap(m_Value + copysignf(std::min(Step, fabsf(Way)), Way));
    }

    float m_Value = 0.0f; // +0x10, from -pi to pi
    float m_Goal = 0.0f;  // +0x18
    float m_Rate = 0.0f;
    float m_MinStep = 0.0f;
    float m_MaxStep = CDampNo<float>::kNoLimit;

    static float Wrap(float Angle) noexcept
    {
        static constexpr float kPi = std::numbers::pi_v<float>;
        static constexpr float kTurn = 2.0f * kPi;

        const float Rest = fmodf(Angle, kTurn);

        return Rest > kPi ? Rest - kTurn : Rest < -kPi ? Rest + kTurn : Rest;
    }
};

/** @brief A value that goes the same way in each step until it is there. Class name from RTTI (vtable 0x140ACE9B0, step 0x1400C1630, read). */
class CLinearNo
{
public:
    /** @brief Frames of 1/60 s. */
    void Step(float Frames) noexcept
    {
        const float Most = m_Step * Frames;
        m_Value += std::max(std::min(m_Goal - m_Value, Most), -Most);
    }

    float m_Value = 0.0f; // +0x10
    float m_Goal = 0.0f;  // +0x18
    float m_Step = 0.0f;  // +0x1C
};

/** @brief A value on its way to another at an even speed. Class name from RTTI (vtable 0x140AF4D80, step 0x14004B9B0, read). */
template <typename T>
class CLinearNoSec
{
public:
    /** @brief From here to Goal; at once if Seconds is 0. Inlined in 0x140844130 and 0x140844230 (read). */
    void Start(const T& Goal, float Seconds) noexcept
    {
        m_Goal = Goal;
        m_Duration = std::max(Seconds, 0.0f);
        m_Value = Seconds > 0.0f ? m_Value : Goal;
        m_Start = m_Value;
        m_Time = Seconds > 0.0f ? 0.0f : m_Time;
    }

    void Step(float Seconds) noexcept
    {
        if (m_Duration <= 0.0f)
        {
            return;
        }

        m_Time += Seconds;

        if (m_Time >= m_Duration)
        {
            m_Value = m_Goal;
            m_Duration = 0.0f;
            return;
        }

        m_Value = (m_Goal - m_Start) * m_Time / m_Duration + m_Start;
    }

    T m_Value = {};          // +0x10
    float m_Time = 0.0f;     // +0x18
    float m_Duration = 0.0f; // +0x1C, 0 when it is there
    T m_Start = {};          // +0x20
    T m_Goal = {};           // +0x24
};

/**
 * @brief A value on its way to another in a given time, slowly at both ends: along an arcus tangent. Class name from RTTI, there for float
 * (step 0x14010FBD0) and math::Vec3 (0x140647980); both read.
 * @tparam IsAngle as CAtanRadNoSec<float> has it (0x14033F040, read): the shorter way round.
 */
template <typename T, bool IsAngle = false>
class CAtanNoSec
{
public:
    void Step(float Seconds) noexcept
    {
        if (m_Time >= m_Duration)
        {
            return;
        }

        m_Time += Seconds;

        if (m_Time >= m_Duration)
        {
            m_Time = m_Duration;
            m_Value = m_Goal;
            return;
        }

        const float Half = atanf(m_Bend * 0.5f);
        const float Part = (atanf((m_Time / m_Duration - 0.5f) * m_Bend) + Half) * (0.5f / Half);

        if constexpr (IsAngle)
        {
            m_Value = CDampRad::Wrap(GetShorterWay(m_Goal - m_Start) * Part + m_Start);
        }
        else
        {
            m_Value = (m_Goal - m_Start) * Part + m_Start;
        }
    }

    T m_Value = {};
    T m_Start = {};
    T m_Goal = {};
    float m_Time = 0.0f;
    float m_Duration = 0.0f;
    float m_Bend = 0.0f; // the steeper in the middle the larger
};

} // namespace tp::mot
