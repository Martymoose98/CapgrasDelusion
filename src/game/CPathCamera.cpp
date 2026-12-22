#include "game/CPathCamera.h"

#include <numbers>

CPathCamera& CPathCamera::GetInstance(void)
{
    static CPathCamera s_Instance;

    return s_Instance;
}

bool CPathCamera::SetPath(const tp::effect_lib::CEmtCameraPlayer& Path) noexcept
{
    if (!Path.IsReady())
    {
        return false;
    }

    m_Path = Path;
    m_PathEnd = Path.GetEnd();
    m_End = m_PathEnd;
    m_Seconds = 0.0f;
    m_bHasEnded = false;
    m_bIsPlaying = false;

    return true;
}

void CPathCamera::Start(float Seconds, float End) noexcept
{
    m_Seconds = Seconds;

    if (End >= 0.0f && m_PathEnd > End)
    {
        m_End = End;
    }

    m_bHasEnded = false;
    m_bIsPlaying = true;
}

void CPathCamera::MoveTo(float Seconds) noexcept
{
    if (!m_bIsPlaying || m_bHasEnded)
    {
        return;
    }

    m_Seconds = Seconds;

    if (Seconds >= m_End)
    {
        m_Seconds = m_End;
        m_bHasEnded = true;
    }

    const tp::effect_lib::CEmtCameraPlayer::View View = m_Path.GetView(m_Seconds);
    m_Matrix = m_Place * View.m_Matrix * tp::K_MATH::MakeRotationY(std::numbers::pi_v<float>);
    m_FieldOfView = View.m_FieldOfView;
}
