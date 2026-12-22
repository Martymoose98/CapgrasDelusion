#include "game/CFixPositionCamera.h"

#include <algorithm>

using tp::K_MATH::CVector;

CFixPositionCamera& CFixPositionCamera::GetInstance(void)
{
    static CFixPositionCamera s_Instance;

    return s_Instance;
}

void CFixPositionCamera::LookAlong(const CVector& Direction) noexcept
{
    static constexpr float kFar = 1.0f; // retail keeps the distance of before; only the direction counts

    m_Watched = {};
    m_Target = m_Eye + Direction * kFar;
}

void CFixPositionCamera::LookAtPlace(const CVector& Place) noexcept
{
    m_Watched = {};
    m_Target = Place;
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
    m_ViewChanging.m_Start = Seconds > 0.0f ? m_FieldOfView : Radians;
    m_ViewChanging.m_Value = m_ViewChanging.m_Start;
    m_ViewChanging.m_Goal = Radians;
    m_ViewChanging.m_Time = 0.0f;
    m_ViewChanging.m_Duration = Seconds;
    m_FieldOfView = m_ViewChanging.m_Value;
}

void CFixPositionCamera::Calculate(bool IsActive, float Seconds)
{
    if (!IsActive)
    {
        return;
    }

    if (const CActor* const pActor = CActor::Find(m_Watched))
    {
        const CVector Place = pActor->GetPosition() + CVector{ 0.0f, m_Height, 0.0f };
        m_Target = m_bFollowsInPart ? FindTargetInPart(m_Eye, Place, m_Middle, m_Shares) : Place;
    }

    m_ViewChanging.Step(Seconds);
    m_FieldOfView = m_ViewChanging.m_Value;

    const CVector Way = m_Target - m_Eye;
    m_Matrix = MakeOrbit(m_Target, GetYawOf(Way), GetPitchOf(Way), 0.0f, tp::K_MATH::GetLength(Way));
}
