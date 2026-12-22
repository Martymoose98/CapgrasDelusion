#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "libtp/math/KMath.h"

namespace tp::mot
{

/** @brief The length of what lies between a value and its goal, for the two types that the game brings to a goal like this. */
inline float GetDistance(float Way) noexcept { return fabsf(Way); }
inline float GetDistance(const K_MATH::CVector& Way) noexcept { return sqrtf(Way.m_X * Way.m_X + Way.m_Y * Way.m_Y + Way.m_Z * Way.m_Z); }

/**
 * @brief A value that goes a share of the way to its goal in each step, not less than m_MinStep and not more than m_MaxStep. Class name
 * from RTTI: CDampNo<K_MATH::CVector> (vtable 0x140AE36B0, step 0x140044950, read) and CDampNo<float> (0x140AE1BF8). Retail strings them on
 * lists that step them all (0x1403FBF50); ours are stepped by whoever has them.
 */
template <typename T>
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
            m_Value = Step >= Distance ? m_Goal : m_Value + Way * (Step / Distance);
        }
    }

    T m_Value = {};             // +0x10, after the vtable and the next one of the list
    T m_Goal = {};              // +0x20
    float m_Rate = 0.0f;        // +0x30
    float m_MinStep = 0.0f;     // +0x34
    float m_MaxStep = kNoLimit; // +0x38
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

/** @brief The same, but slowly at both ends, along an arc tangent. Class name from RTTI (vtable 0x140AE1C08, step 0x14010FBD0, read). */
template <typename T>
class CAtanNoSec
{
public:
    /** @param Sharpness from 0 for an even speed to 1. Inlined in 0x140125C10 (read). */
    void Start(const T& From, const T& Goal, float Seconds, float Sharpness) noexcept
    {
        static constexpr float kSharpest = 16.0f; // 0x140ABDC40
        static constexpr float kEvenest = 0.01f;  // 0x140D4F030

        m_Start = Seconds > 0.0f ? From : Goal;
        m_Goal = Goal;
        m_Value = m_Start;
        m_Time = 0.0f;
        m_Duration = std::max(Seconds, 0.0f);
        m_Sharpness = std::clamp(Sharpness * kSharpest, kEvenest, kSharpest);
    }

    void Step(float Seconds) noexcept
    {
        static constexpr float kMiddle = 0.5f;

        if (m_Time >= m_Duration)
        {
            return;
        }

        m_Time = std::min(m_Time + Seconds, m_Duration);

        if (m_Time >= m_Duration)
        {
            m_Value = m_Goal;
            return;
        }

        const float End = atanf(m_Sharpness * kMiddle);
        const float Share = (atanf((m_Time / m_Duration - kMiddle) * m_Sharpness) + End) * (kMiddle / End);
        m_Value = (m_Goal - m_Start) * Share + m_Start;
    }

    T m_Value = {};           // +0x10
    float m_Time = 0.0f;      // +0x18
    float m_Duration = 0.0f;  // +0x1C
    T m_Start = {};           // +0x20
    T m_Goal = {};            // +0x24
    float m_Sharpness = 1.0f; // +0x28
};

} // namespace tp::mot
