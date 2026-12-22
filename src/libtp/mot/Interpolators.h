#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <type_traits>

#include "libtp/math/KMath.h"

namespace tp::mot
{

/**
 * @brief Comes nearer to its target by a share of what is left. Class name from RTTI, there for float (0x14010FCB0) and tp::math::Vec3
 * (0x140647AB0); both read. Vec3 is K_MATH::CVector here.
 */
template <typename T>
class CDampNo
{
public:
    static constexpr float kNoLimit = 1e9f;

    T m_Value = {};       // +0x10
    T m_Target = {};      // +0x18
    float m_Rate = 0.0f;  // the share, in a sixtieth of a second
    float m_Least = 0.0f; // it goes at least so far, and at most so far, in a sixtieth of a second
    float m_Most = kNoLimit;

    /** @param Frames sixtieths of a second. */
    void Update(float Frames) noexcept
    {
        if (m_Rate >= 1.0f)
        {
            m_Value = m_Target;

            return;
        }

        const float Share = std::min(m_Rate * Frames, 1.0f);

        if (m_Least <= 0.0f && m_Most >= kNoLimit)
        {
            m_Value = (m_Target - m_Value) * Share + m_Value;
        }
        else
        {
            GoLimited(Share, m_Least * Frames, m_Most * Frames);
        }
    }

private:
    void GoLimited(float Share, float Least, float Most) noexcept
    {
        const T Left = m_Target - m_Value;

        if constexpr (std::is_same_v<T, float>)
        {
            const float Length = std::fabs(Left);
            const float Step = std::clamp(Share * Length, Least, std::max(Least, Most));
            m_Value = Step >= Length ? m_Value + Left : m_Value + std::copysign(Step, Left);
        }
        else
        {
            const float Length = K_MATH::GetLength(Left);
            const float Step = std::min(std::clamp(Share * Length, Least, std::max(Least, Most)), Length);

            // As in retail, which multiplies by the whole way that is left and not by its direction: a short way takes longer, a long one
            // goes too far.
            m_Value = Step == Length ? m_Target : m_Value + Left * Step;
        }
    }
};

/** @brief The same for an angle, which goes the shorter way round. Class name from RTTI (0x140136570, read). */
class CDampRad
{
public:
    float m_Value = 0.0f;  // +0x10, from -pi to pi
    float m_Target = 0.0f; // +0x18
    float m_Rate = 0.0f;
    float m_Least = 0.0f;
    float m_Most = CDampNo<float>::kNoLimit;

    void Update(float Frames) noexcept
    {
        if (m_Rate >= 1.0f)
        {
            m_Value = Wrap(m_Target);

            return;
        }

        const float Left = Wrap(m_Target - m_Value);
        const float Length = std::fabs(Left);
        const float Step = std::min(std::clamp(std::min(m_Rate * Frames, 1.0f) * Length, m_Least * Frames, m_Most * Frames), Length);
        m_Value = Wrap(m_Value + std::copysign(Step, Left));
    }

private:
    static float Wrap(float Angle) noexcept
    {
        static constexpr float kPi = std::numbers::pi_v<float>;
        static constexpr float kTurn = 2.0f * kPi;

        const float Rest = std::fmod(Angle, kTurn);

        return Rest > kPi ? Rest - kTurn : Rest < -kPi ? Rest + kTurn : Rest;
    }
};

/**
 * @brief Goes from a start to a target in a given time, slowly at both ends: along an arcus tangent. Class name from RTTI, there for float
 * (0x14010FBD0) and tp::math::Vec3 (0x140647980); both read.
 */
template <typename T>
class CAtanNoSec
{
public:
    T m_Value = {};
    T m_Start = {};
    T m_Target = {};
    float m_Time = 0.0f;
    float m_Duration = 0.0f;
    float m_Bend = 0.0f; // the steeper in the middle the larger

    void Update(float Seconds) noexcept
    {
        if (m_Time >= m_Duration)
        {
            return;
        }

        m_Time += Seconds;

        if (m_Time >= m_Duration)
        {
            m_Time = m_Duration;
            m_Value = m_Target;

            return;
        }

        const float Half = std::atan(m_Bend * 0.5f);
        const float Part = (std::atan((m_Time / m_Duration - 0.5f) * m_Bend) + Half) * (0.5f / Half);
        m_Value = (m_Target - m_Start) * Part + m_Start;
    }
};

} // namespace tp::mot
