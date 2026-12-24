#include "game/CScriptCamera.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "game/CScriptMan.h"

using namespace tp::K_MATH;

CScriptCamera& CScriptCamera::GetInstance(void)
{
    static CScriptCamera s_Instance;

    return s_Instance;
}

void CScriptCamera::SetStart(const View& From) noexcept
{
    m_Start = From;
    m_Radius = kNoCircle;
}

void CScriptCamera::SetEnd(const View& To) noexcept
{
    m_End = To;
    m_Radius = kNoCircle;
}

void CScriptCamera::SetCircle(const CVector& Middle, float Radius, float Yaw, float YawWay, float Pitch, float PitchWay) noexcept
{
    static constexpr float kHalfTurn = std::numbers::pi_v<float>;

    // The angle of a script is where the camera looks, and it stands on the other side.
    m_bGoes = false;
    m_bIsThere = false;
    m_Radius = Radius;
    m_Yaw[0] = Yaw - kHalfTurn;
    m_Yaw[1] = Yaw + YawWay - kHalfTurn;
    m_Pitch[0] = -Pitch;
    m_Pitch[1] = -(Pitch + PitchWay);

    m_Start = { {}, Middle, 0.0f };
    m_End = m_Start;
    m_Start.m_Eye = GetPlaceOnCircle(0.0f);
    m_End.m_Eye = m_Start.m_Eye;
}

void CScriptCamera::Start(float Seconds, float SpeedsUp, float SlowsDown) noexcept
{
    static constexpr float kShareOfSlowTime = 0.5f; // of the way that it would go at its full speed

    m_SpeedsUp = SpeedsUp;
    m_SlowsDown = SlowsDown;
    m_SpeedingTime = 0.0f;
    m_SlowingLeft = SlowsDown;
    m_Duration = std::max(Seconds - (SpeedsUp + SlowsDown) * kShareOfSlowTime, 0.0f);
    m_Time = 0.0f;
    m_bGoes = true;
    m_bIsThere = false;
}

void CScriptCamera::OnActivate(void)
{
    m_bGoes = false;
    m_bIsThere = false;
}

CVector CScriptCamera::GetPlaceOnCircle(float Share) const noexcept
{
    const CMatrix Turned = MakeRotationY(std::lerp(m_Yaw[0], m_Yaw[1], Share)) * MakeRotationX(std::lerp(m_Pitch[0], m_Pitch[1], Share));

    return m_Start.m_Target + Turned.GetColumn(kForwardColumn) * m_Radius;
}

CScriptCamera::View CScriptCamera::GetView(float Share) const noexcept
{
    if (m_Radius >= 0.0f)
    {
        return { GetPlaceOnCircle(Share), m_Start.m_Target, m_Start.m_Roll };
    }

    return { m_Start.m_Eye + (m_End.m_Eye - m_Start.m_Eye) * Share, m_Start.m_Target + (m_End.m_Target - m_Start.m_Target) * Share,
             std::lerp(m_Start.m_Roll, m_End.m_Roll, Share) };
}

/** @brief The time does not go on evenly, but by a parabola at both ends. In 0x14033AAD0 (read). */
void CScriptCamera::Advance(float Seconds) noexcept
{
    m_Time += Seconds;

    if (m_SpeedsUp > m_SpeedingTime)
    {
        const float Time = m_SpeedingTime == 0.0f ? m_Time : m_SpeedingTime;
        m_SpeedingTime = Time + Seconds;
        m_Time = std::min(0.5f / m_SpeedsUp * Time * Time, m_SpeedsUp);
    }

    const float Half = m_SlowsDown * 0.5f;
    const float SlowsFrom = m_Duration - Half;

    if (m_SlowsDown > 0.0f && m_Time >= SlowsFrom)
    {
        const float Left = m_SlowingLeft == m_SlowsDown ? m_SlowingLeft - (m_Time - SlowsFrom) : m_SlowingLeft;
        m_Time = SlowsFrom + Half - std::max(Half / (m_SlowsDown * m_SlowsDown) * Left * Left, 0.0f);
        m_SlowingLeft = std::max(Left - Seconds, 0.0f);
    }
}

void CScriptCamera::Calculate(bool IsActive, float Seconds)
{
    static constexpr uint32_t kPauseOfCameras = 0x10;

    if (!IsActive || (CScriptMan::GetInstance().GetPause() & kPauseOfCameras) != 0)
    {
        return;
    }

    View Now = GetView(m_bIsThere ? 1.0f : 0.0f);

    if (m_bGoes && !m_bIsThere)
    {
        // Without a duration it is there in the next frame.
        Now = GetView(m_Duration > 0.0f ? std::clamp(m_Time / m_Duration, 0.0f, 1.0f) : 0.0f);

        if (m_Time < m_Duration)
        {
            Advance(Seconds);
        }
        else
        {
            m_bIsThere = true;
        }
    }

    const CVector Way = Now.m_Target - Now.m_Eye;
    m_Distance = GetLength(Way);
    m_Target = Now.m_Target;
    m_Matrix = MakeOrbit(Now.m_Target, GetYawOf(Way), GetPitchOf(Way), Now.m_Roll, m_Distance);
}
