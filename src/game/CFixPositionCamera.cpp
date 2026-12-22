#include "game/CFixPositionCamera.h"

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
        m_Target = pActor->GetPosition() + CVector{ 0.0f, m_Height, 0.0f };
    }

    m_ViewChanging.Step(Seconds);
    m_FieldOfView = m_ViewChanging.m_Value;

    const CVector Way = m_Target - m_Eye;
    m_Matrix = MakeOrbit(m_Target, GetYawOf(Way), GetPitchOf(Way), 0.0f, tp::K_MATH::GetLength(Way));
}
