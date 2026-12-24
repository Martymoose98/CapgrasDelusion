#include "game/CFixPositionCamera.h"

#include <algorithm>

using tp::K_MATH::CVector;

static constexpr float kFramesPerSecond = 60.0f;

CFixPositionCamera& CFixPositionCamera::GetInstance(void)
{
    static CFixPositionCamera s_Instance;

    return s_Instance;
}

CFixPositionCamera::CFixPositionCamera(void) noexcept
{
    static constexpr float kBend = 0.4f * 16.0f; // 0x14033FEB0

    m_Eye.m_Bend = m_TargetWay.m_Bend = m_ViewChanging.m_Bend = kBend;
}

template <typename Value>
void CFixPositionCamera::Start(tp::mot::CAtanNoSec<Value>& Way, const Value& From, const Value& To, float Seconds) noexcept
{
    const bool IsAtOnce = Seconds <= 0.0f;

    Way.m_Start = IsAtOnce ? To : From;
    Way.m_Value = Way.m_Start;
    Way.m_Goal = To;
    Way.m_Time = 0.0f;
    Way.m_Duration = IsAtOnce ? 0.0f : Seconds;
}

void CFixPositionCamera::SetPlace(const CVector& Place, float Seconds) noexcept { Start(m_Eye, m_Eye.m_Value, Place, Seconds); }

void CFixPositionCamera::LookAlong(const CVector& Direction, float Seconds) noexcept
{
    m_Watched = {};
    Start(m_TargetWay, m_Target, m_Eye.m_Goal + Direction * m_Distance, Seconds);
}

void CFixPositionCamera::LookAtPlace(const CVector& Place) noexcept
{
    m_Watched = {};
    m_Target = Place;
    Start(m_TargetWay, Place, Place, 0.0f);
}

void CFixPositionCamera::LookAt(const CActor& Actor, float Height) noexcept
{
    m_Watched = Actor.GetHandle();
    m_Height = Height;
    m_bFollowsInPart = false;
}

void CFixPositionCamera::LookAtInPart(const CActor& Actor, float Height, const CVector& Middle, const CVector& Shares) noexcept
{
    LookAt(Actor, Height);
    m_Middle = Middle;
    m_Shares = Shares;
    m_bFollowsInPart = true;
}

/** @brief On the ground, of a length of 1, or nothing. */
static CVector GetDirectionOnGround(const CVector& Way, float& Length) noexcept
{
    const CVector OnGround = { Way.m_X, 0.0f, Way.m_Z };
    Length = tp::K_MATH::GetLength(OnGround);

    return Length > 0.0f ? OnGround * (1.0f / Length) : CVector{};
}

CVector CFixPositionCamera::FindTargetInPart(const CVector& Eye, const CVector& Actor, const CVector& Middle,
                                             const CVector& Shares) noexcept
{
    float Distance = 0.0f;
    GetDirectionOnGround(Actor - Eye, Distance);

    if (Distance <= 0.0f)
    {
        return Actor;
    }

    CVector Target = Middle;

    if (Shares.m_X > 0.0f || Shares.m_Z > 0.0f)
    {
        const CVector OnGround = { Eye.m_X, 0.0f, Eye.m_Z };
        const CVector Way = CVector{ Actor.m_X, 0.0f, Actor.m_Z } - OnGround;
        float Unused = 0.0f;
        const CVector Line = GetDirectionOnGround(Middle - Eye, Unused);

        // Retail does not divide by the distance before it takes this for a cosine, so it is 1 as soon as the actor is a metre along
        // the line.
        const float Along = std::clamp(Line.m_X * Way.m_X + Line.m_Z * Way.m_Z, -1.0f, 1.0f) * Distance;
        const CVector Beside = Way - Line * Along;

        Target = OnGround + Beside * Shares.m_X + Line * (Along * Shares.m_Z);
    }

    Target.m_Y = Eye.m_Y + (Actor.m_Y - Eye.m_Y) * Shares.m_Y;

    return Target;
}

void CFixPositionCamera::SetFieldOfView(float Radians, float Seconds) noexcept
{
    Start(m_ViewChanging, m_FieldOfView, Radians, Seconds);
    m_FieldOfView = m_ViewChanging.m_Value;
}

void CFixPositionCamera::Calculate(bool IsActive, float Seconds)
{
    if (!IsActive)
    {
        m_bIsNew = true;
        return;
    }

    m_Eye.Step(Seconds);
    m_TargetWay.Step(Seconds);
    m_ViewChanging.Step(Seconds);

    const CVector& Eye = m_Eye.m_Value;
    m_Target = m_TargetWay.m_Value;

    if (const CActor* const pActor = CActor::Find(m_Watched))
    {
        const CVector Place = pActor->GetPosition() + CVector{ 0.0f, m_Height, 0.0f };
        const CVector Wanted = m_bFollowsInPart ? FindTargetInPart(Eye, Place, m_Middle, m_Shares) : Place;

        if (m_LookRate && !m_bIsNew)
        {
            tp::mot::CDampNo<CVector, true> Damp;
            Damp.m_Value = m_Target;
            Damp.m_Goal = Wanted;
            Damp.m_Rate = *m_LookRate;
            Damp.Step(Seconds * kFramesPerSecond);
            m_Target = Damp.m_Value;
        }
        else
        {
            m_Target = Wanted;
        }

        Start(m_TargetWay, m_Target, m_Target, 0.0f);
    }

    m_bIsNew = false;
    m_FieldOfView = m_ViewChanging.m_Value;

    const CVector Way = m_Target - Eye;
    m_Distance = tp::K_MATH::GetLength(Way);
    m_Matrix = MakeOrbit(m_Target, GetYawOf(Way), GetPitchOf(Way), 0.0f, m_Distance);
}
