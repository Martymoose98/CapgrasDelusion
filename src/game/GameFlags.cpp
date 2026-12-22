#include "game/GameFlags.h"

#include "capgras/Log.h"

static bool IsInside(int32_t Number, int32_t Count) noexcept
{
    return Number >= 0 && Number < Count;
}

GameFlags& GameFlags::GetInstance(void)
{
    static GameFlags s_Instance;

    return s_Instance;
}

bool GameFlags::IsOn(Set Which, int32_t Flag) const noexcept
{
    return IsInside(Flag, kFlagCount) && m_Sets[static_cast<size_t>(Which)].m_Flags[Flag];
}

void GameFlags::SetOn(Set Which, int32_t Flag, bool IsOn) noexcept
{
    if (!IsInside(Flag, kFlagCount))
    {
        return;
    }

    if (IsOn)
    {
        capgras::NotBuilt(0x1403B9930, "quests that go on with a flag of the story");
    }

    m_Sets[static_cast<size_t>(Which)].m_Flags[Flag] = IsOn;
}

int32_t GameFlags::GetCounter(Set Which, int32_t Counter) const noexcept
{
    return IsInside(Counter, kCounterCount) ? m_Sets[static_cast<size_t>(Which)].m_Counters[Counter] : 0;
}

void GameFlags::SetCounter(Set Which, int32_t Counter, int32_t Value) noexcept
{
    if (IsInside(Counter, kCounterCount))
    {
        m_Sets[static_cast<size_t>(Which)].m_Counters[Counter] = static_cast<uint8_t>(Value);
    }
}
