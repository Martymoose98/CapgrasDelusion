#pragma once

#include "libtp/mot/Damping.h"

/**
 * @brief A number on its way to another: either a share of what is left in each step, or within a time, slowly at first and at the end, and
 * only the very last of it by such shares. Class name from RTTI: lerp_parameter<float> (vtable 0x140AF42F0).
 */
class lerp_parameter
{
public:
    /**
     * @param Nothing when so little is left it is there. +0x6C
     * @param MinStep the least that it goes by shares in 1/60 s. +0x30
     */
    explicit lerp_parameter(float Nothing = 0.0f, float MinStep = 0.0f) noexcept : m_Nothing(Nothing) { m_Damped.m_MinStep = MinStep; }

    /**
     * @brief 0x140125C10 (read), for a way with a time.
     * @param Sharpness from 0 for even to 1 for almost all of the way in the middle
     * @param Rest the share of the time after which the rest goes by Rate
     */
    void Start(float From, float To, float Seconds, float Sharpness, float Rest, float Rate) noexcept
    {
        m_Timed.Start(From, To, Seconds, Sharpness);
        m_Damped.m_Rate = Rate;
        m_Damped.m_Value = m_Timed.m_Value;
        m_Damped.m_Goal = To;
        m_Rest = Rest;
        m_bIsTimed = Seconds > 0.0f;
    }

    /** @brief 0x140125C10 (read), for a way without a time, from where it is. Rate: the share in 1/60 s; at once if that is not between 0 and 1. */
    void GoTo(float Goal, float Rate) noexcept
    {
        m_Damped.m_Goal = Goal;
        m_Damped.m_Value = Rate > 0.0f && Rate < 1.0f ? m_Damped.m_Value : Goal;
        m_Damped.m_Rate = Rate;
        m_bIsTimed = false;
    }

    /** @brief At rest at a value. */
    void Set(float Value) noexcept
    {
        m_Damped.m_Value = Value;
        m_Damped.m_Goal = Value;
        m_bIsTimed = false;
    }

    /** @brief 0x14015CB00 (read). */
    void Step(float Seconds) noexcept
    {
        static constexpr float kFramesPerSecond = 60.0f;

        if (!m_bIsTimed)
        {
            m_Damped.Step(Seconds * kFramesPerSecond);
            m_Damped.m_Value = fabsf(m_Damped.m_Goal - m_Damped.m_Value) <= m_Nothing ? m_Damped.m_Goal : m_Damped.m_Value;
            return;
        }

        m_Timed.Step(Seconds);
        m_Damped.m_Value = m_Timed.m_Value;
        m_bIsTimed = m_Timed.m_Time < m_Timed.m_Duration * m_Rest;
    }

    float GetValue(void) const noexcept { return m_Damped.m_Value; }

    /** @brief Slot 1: 0x14015E1C0 (read). */
    bool IsOnTheWay(void) const noexcept { return m_bIsTimed || m_Damped.m_Value != m_Damped.m_Goal; }

private:
    tp::mot::CDampNo<float> m_Damped;   // +0x10
    tp::mot::CAtanNoSec<float> m_Timed; // +0x38
    float m_Nothing;                    // +0x6C
    float m_Rest = 1.0f;                // +0x7C
    bool m_bIsTimed = false;            // +0x08
};
