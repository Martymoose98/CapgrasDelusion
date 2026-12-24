#include "game/HitStop.h"

#include <algorithm>

#include "game/BuddyTurn.h"
#include "game/PlayerSpec.h"

namespace snow
{

HitStop& HitStop::GetInstance(void)
{
    static HitStop s_Instance;

    return s_Instance;
}

void HitStop::Start(const HitStopSpec& Spec, const HitRates* pRates) noexcept
{
    if (BuddyTurn::IsOn())
    {
        return;
    }

    static constexpr float kSecondsPerFrame = 0.016666668f;

    if (Spec.m_Seconds <= 0.0f && Spec.m_OtherSeconds <= 0.0f)
    {
        return;
    }

    m_Seconds = Spec.m_Seconds * (pRates != nullptr ? pRates->m_StopTime : 1.0f);
    m_Pause = Spec.m_PauseFrames * kSecondsPerFrame;

    if (const float Rate = Spec.m_Rate * (pRates != nullptr ? pRates->m_StopRate : 1.0f); Rate >= 0.0f)
    {
        m_Rate = std::min(Rate, 1.0f);
    }
}

void HitStop::Update(float Seconds) noexcept
{
    m_Seconds = std::max(m_Seconds - Seconds, 0.0f);
    m_Pause = std::max(m_Pause - Seconds, 0.0f);
}

float HitStop::GetRate(void) const noexcept
{
    if (m_Pause > 0.0f)
    {
        return 0.0f;
    }

    return m_Seconds > 0.0f ? m_Rate : 1.0f;
}

} // namespace snow
