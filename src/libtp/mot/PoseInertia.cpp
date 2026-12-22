#include "libtp/mot/PoseInertia.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace tp::mot
{

static constexpr float kPi = std::numbers::pi_v<float>;
static constexpr float kTwoPi = 2.0f * kPi;
static constexpr float kShortestAxis = 0.0000001f;       // 0x1408DF390, squared
static constexpr float kShortestWay = 0.00000011920929f; // 0x1408DFAE0
static constexpr uint32_t kPosesForSpeed = 2;

static float Dot(const K_MATH::CVector& Left, const K_MATH::CVector& Right) noexcept
{
    return Left.m_X * Right.m_X + Left.m_Y * Right.m_Y + Left.m_Z * Right.m_Z;
}

/** @brief The same direction as an angle from -pi to pi. */
static float WrapAngle(float Angle) noexcept
{
    const float Rest = fmodf(Angle, kTwoPi);

    if (Rest > kPi)
    {
        return Rest - kTwoPi;
    }

    return Rest < -kPi ? Rest + kTwoPi : Rest;
}

/**
 * @brief The same as 0x1408DF200 does it (read): exactly half a turn becomes -pi here and pi above. The rotation is the same, but the sign
 * of its quaternion says which way a later passage between two channels goes.
 */
static float WrapCurveAngle(float Angle) noexcept
{
    const float Turns = truncf((Angle + copysignf(kPi, Angle)) * (1.0f / kTwoPi));

    return Angle - Turns * kTwoPi;
}

/** @brief The turn that leads from one rotation to another. */
static K_MATH::CQuaternion GetDifference(const K_MATH::CQuaternion& To, const K_MATH::CQuaternion& From) noexcept
{
    const K_MATH::CQuaternion Turn = To * K_MATH::CQuaternion{ -From.m_X, -From.m_Y, -From.m_Z, From.m_W };
    const float Factor = 1.0f / sqrtf(Turn.m_X * Turn.m_X + Turn.m_Y * Turn.m_Y + Turn.m_Z * Turn.m_Z + Turn.m_W * Turn.m_W);

    return { Turn.m_X * Factor, Turn.m_Y * Factor, Turn.m_Z * Factor, Turn.m_W * Factor };
}

void PoseInertia::Curve::Set(float Value, float Speed, float Seconds) noexcept
{
    *this = Curve();
    m_Value = Value;
    m_Speed = Speed;

    if (Value == 0.0f)
    {
        return;
    }

    // Five times the way at this speed: a longer curve would cross 0 and come back.
    const bool Closing = Speed != 0.0f && Value / Speed < 0.0f;
    const float T = Closing ? std::min(Seconds, Value * -5.0f / Speed) : Seconds;
    const float T2 = T * T;
    const float T3 = T2 * T;
    const float Way = Speed * T;

    // The curve of the fifth degree with this value and speed, and with 0 for value, speed and acceleration at T.
    m_Seconds = T;
    m_Acceleration = (Value * -20.0f - Speed * 8.0f * T) / T2;

    const float Bend = m_Acceleration * T2;

    m_Fifth = (Bend + Way * 6.0f + Value * 12.0f) / (T3 * T2 * -2.0f);
    m_Fourth = (Bend * 3.0f + Way * 16.0f + Value * 30.0f) / (T2 * T2 * 2.0f);
    m_Third = (Bend * 3.0f + Way * 12.0f + Value * 20.0f) / (T3 * -2.0f);
}

float PoseInertia::Curve::Get(float Seconds) const noexcept
{
    const float T = std::min(Seconds, m_Seconds);
    const float T2 = T * T;
    const float T3 = T2 * T;

    return T2 * T3 * m_Fifth + T2 * T2 * m_Fourth + T3 * m_Third + m_Acceleration * 0.5f * T2 + T * m_Speed + m_Value;
}

void PoseInertia::Begin(float Seconds) noexcept
{
    m_Seconds = Seconds;
    m_Passed = 0.0f;
    m_bActive = false;
}

void PoseInertia::Advance(float Seconds) noexcept
{
    m_Step = Seconds;
    m_bRemembered = false;
}

void PoseInertia::SetTurn(Bone& Target, const K_MATH::CQuaternion& New, float Step, float Seconds) noexcept
{
    const K_MATH::CQuaternion Last = GetDifference(Target.m_Last.m_Rotation, New);
    const K_MATH::CQuaternion Before = GetDifference(Target.m_BeforeLast.m_Rotation, New);
    const K_MATH::CVector Axis = { Last.m_X, Last.m_Y, Last.m_Z };
    const float Length2 = Dot(Axis, Axis);

    Target.m_Axis = Length2 > kShortestAxis ? Axis * (1.0f / sqrtf(Length2)) : K_MATH::CVector();

    const float Angle = WrapAngle(2.0f * acosf(Last.m_W));
    const float AlongAxis = Dot({ Before.m_X, Before.m_Y, Before.m_Z }, Target.m_Axis);
    const float AngleBefore = Before.m_W != 0.0f ? WrapAngle(2.0f * atanf(AlongAxis / Before.m_W)) : kPi;

    Target.m_Angle.Set(Angle, WrapAngle(Angle - AngleBefore) / Step, Seconds);
}

void PoseInertia::SetCurves(std::span<const BonePose> Pose) noexcept
{
    if (m_Seconds <= 0.0f)
    {
        return;
    }

    for (size_t Index = 0; Index < m_Bones.size(); ++Index)
    {
        Bone& Target = m_Bones[Index];
        SetTurn(Target, Pose[Index].m_Rotation, m_PreviousStep, m_Seconds);

        const K_MATH::CVector Way = Target.m_Last.m_Position - Pose[Index].m_Position;
        const float Distance = sqrtf(Dot(Way, Way));
        float Speed = 0.0f;
        Target.m_Direction = {};

        if (Distance >= kShortestWay)
        {
            Target.m_Direction = Way * (1.0f / Distance);
            Speed = (Distance - Dot(Target.m_BeforeLast.m_Position - Pose[Index].m_Position, Target.m_Direction)) / m_PreviousStep;
        }

        Target.m_Distance.Set(Distance, Speed, m_Seconds);
    }
}

void PoseInertia::Apply(std::span<BonePose> Pose)
{
    // Another number of bones is another skeleton, whose poses say nothing about this one's.
    if (m_Bones.size() != Pose.size())
    {
        m_Bones.assign(Pose.size(), Bone());
        m_PoseCount = 0;
    }

    if (m_Passed < m_Seconds && !m_bActive)
    {
        if (m_PoseCount < kPosesForSpeed)
        {
            Begin(0.0f);
            m_bRemembered = false;
        }
        else
        {
            SetCurves(Pose);
            m_bActive = true;
        }
    }

    if (m_Passed < m_Seconds && m_bActive)
    {
        for (size_t Index = 0; Index < Pose.size(); ++Index)
        {
            const Bone& Source = m_Bones[Index];
            const float Half = WrapCurveAngle(Source.m_Angle.Get(m_Passed)) * 0.5f;
            const K_MATH::CVector Axis = Source.m_Axis * sinf(Half);

            Pose[Index].m_Rotation = K_MATH::CQuaternion{ Axis.m_X, Axis.m_Y, Axis.m_Z, cosf(Half) } * Pose[Index].m_Rotation;
            Pose[Index].m_Position = Pose[Index].m_Position + Source.m_Direction * Source.m_Distance.Get(m_Passed);
        }
    }

    if (m_bRemembered)
    {
        return;
    }

    m_bRemembered = true;

    if (m_Passed < m_Seconds && m_bActive)
    {
        m_Passed += m_Step;
        m_bActive = m_Passed < m_Seconds;
    }

    m_PreviousStep = m_Step;
    ++m_PoseCount;

    for (size_t Index = 0; Index < Pose.size(); ++Index)
    {
        m_Bones[Index].m_BeforeLast = m_Bones[Index].m_Last;
        m_Bones[Index].m_Last = Pose[Index];
    }
}

} // namespace tp::mot
