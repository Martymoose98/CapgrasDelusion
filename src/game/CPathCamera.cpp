#include "game/CPathCamera.h"

#include <numbers>
#include <utility>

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
    m_bGoesAlone = false;
    m_OnEnd = nullptr;
}

void CPathCamera::StartAlone(float Speed, std::function<void(void)> OnEnd)
{
    static constexpr float kToItsEnd = -1.0f;

    Start(0.0f, kToItsEnd);
    m_bGoesAlone = true;
    m_Speed = Speed;
    m_OnEnd = std::move(OnEnd);
}

void CPathCamera::Calculate(bool IsActive, float Seconds)
{
    if (!IsActive || !m_bIsPlaying || !m_bGoesAlone)
    {
        return;
    }

    MoveTo(m_Seconds + Seconds * m_Speed);

    if (const std::function<void(void)> OnEnd = m_bHasEnded ? std::exchange(m_OnEnd, nullptr) : nullptr)
    {
        OnEnd();
    }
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
