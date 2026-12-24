#include "game/GameSpeed.h"

#include "game/BuddyTurn.h"

namespace snow
{

GameSpeed& GameSpeed::GetInstance(void)
{
    static GameSpeed s_Instance;

    return s_Instance;
}

void GameSpeed::Start(float Rate, float Seconds, Until End) noexcept
{
    if (BuddyTurn::IsOn())
    {
        return;
    }

    m_Goal = Rate;
    m_Seconds = Seconds;
    m_Until = End;
    m_Rate = Seconds > 0.0f ? m_Rate : Rate;
}

void GameSpeed::End(Until Which) noexcept
{
    if (BuddyTurn::IsOn())
    {
        return;
    }

    if (Which == Until::State || m_Until == Until::Action)
    {
        const float LastingRate = m_LastingRate;
        *this = GameSpeed();
        m_LastingRate = LastingRate;
    }
}

void GameSpeed::Update(float Seconds) noexcept
{
    if (m_Seconds <= 0.0f)
    {
        return;
    }

    m_Rate = Seconds < m_Seconds ? m_Rate + (m_Goal - m_Rate) * Seconds / m_Seconds : m_Goal;
    m_Seconds -= Seconds;
}

} // namespace snow
