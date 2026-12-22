#include "game/StateActionSequential.h"

#include <algorithm>
#include <cstdio>

#include "capgras/Log.h"
#include "game/ActorActionBody.h"

namespace snow
{

using Flags = command::RaiseFlag;

void StateActionSequential::OnStart(void)
{
    m_Number = 0;
    m_NextNumber = 0;
    StartPart(Part::Begin);
}

void StateActionSequential::StartPart(Part Next)
{
    const auto GetNumber = [this](int32_t Usual) { return m_NextNumber > 0 ? m_NextNumber : Usual; };
    const auto Play = [this](const char* PartName, int32_t Number)
    {
        char Ending[16] = "";

        if (Number > 0)
        {
            snprintf(Ending, sizeof(Ending), "_%02d", Number);
        }

        return m_Actor.PlayAction((m_Name + PartName + Ending).c_str());
    };

    m_Part = Next;

    if (m_Part == Part::Begin)
    {
        m_Part = Play("_begin", 0) ? Part::Begin : Part::None;

        return;
    }

    if (m_Part == Part::Exec)
    {
        const int32_t Number = GetNumber(m_Number + 1);
        m_NextNumber = 0;

        if (Play("_exec", Number))
        {
            m_Number = Number;

            return;
        }
    }

    const int32_t Number = GetNumber(std::max(m_Number, 1));
    m_NextNumber = 0;
    m_Part = Play("_end", Number) ? Part::End : Part::None;
    m_Number = Number;
}

bool StateActionSequential::HasStick(uint8_t Flag, bool IsOut) const noexcept
{
    const Flags* const pFlag = m_Actor.GetFlag(Flag);

    if (pFlag == nullptr || pFlag->m_Value < 0)
    {
        return false;
    }

    if (pFlag->m_PartCount > 0)
    {
        capgras::NotBuilt(0x14059A050, "states that wait for the stick to point somewhere, or for some time");
    }

    const float Length = tp::K_MATH::GetLength(m_Actor.GetStick());

    return IsOut ? Length >= pFlag->m_Number : Length <= pFlag->m_Number;
}

std::optional<StateActionSequential::Part> StateActionSequential::FindNextPart(void) noexcept
{
    const bool IsLast = m_Part == Part::End;
    const auto Take = [this](uint8_t Flag, Part Next)
    {
        const int32_t Number = m_Actor.GetFlag(Flag)->m_Value;
        m_NextNumber = Number > 0 ? Number : m_NextNumber;

        return Next;
    };

    if (!IsLast && m_Actor.HasFlag(Flags::Flag_ToExec))
    {
        return Take(Flags::Flag_ToExec, Part::Exec);
    }

    if (!IsLast && m_Actor.HasFlag(Flags::Flag_ToEnd))
    {
        return Take(Flags::Flag_ToEnd, Part::End);
    }

    if (HasStick(Flags::Flag_StickOutEnd, true))
    {
        return Take(Flags::Flag_StickOutEnd, IsLast ? Part::None : Part::End);
    }

    if (HasStick(Flags::Flag_StickInEnd, false))
    {
        return Take(Flags::Flag_StickInEnd, IsLast ? Part::None : Part::End);
    }

    if (!IsLast && HasStick(Flags::Flag_StickOutExec, true))
    {
        return Take(Flags::Flag_StickOutExec, Part::Exec);
    }

    if (!IsLast && HasStick(Flags::Flag_StickInExec, false))
    {
        return Take(Flags::Flag_StickInExec, Part::Exec);
    }

    if (!m_Actor.IsActionPlaying())
    {
        return IsLast ? Part::None : Part::Exec;
    }

    return std::nullopt;
}

bool StateActionSequential::Update(float Seconds)
{
    if (m_Part == Part::None || m_Actor.HasFlag(Flags::Flag_Over))
    {
        return true;
    }

    UpdatePart(Seconds);

    const std::optional<Part> Next = FindNextPart();

    if (Next == Part::None)
    {
        return true;
    }

    if (Next.has_value())
    {
        StartPart(*Next);
    }

    return false;
}

} // namespace snow
