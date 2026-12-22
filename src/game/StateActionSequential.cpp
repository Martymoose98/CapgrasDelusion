#include "game/StateActionSequential.h"

#include <algorithm>
#include <cstdio>

#include "capgras/Log.h"
#include "game/ActorActionBody.h"
#include "game/DamageInfo.h"

namespace snow
{

using Flags = command::RaiseFlag;

void StateActionBase::TakeBody(void) noexcept
{
    ActionStateController& Controller = m_Actor.GetController();
    Controller.m_BodyUse = BodyUse::State;

    if (GetWish() != Wish::None && m_Actor.GetAirTime() > 0.0f)
    {
        ++Controller.m_AirCounts[static_cast<size_t>(GetWish())];
    }
}

void StateActionSequential::OnStart(void)
{
    m_Number = 0;
    m_NextNumber = 0;
    StartPart(m_bBeginsInMiddle ? Part::Exec : Part::Begin);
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

        const std::string Name = m_Name + PartName + Ending;
        const std::string NameInAir = Name + "_a";

        if (m_bHasActionsInAir && m_Actor.GetAirTime() > 0.0f && m_Actor.HasAction(NameInAir.c_str()))
        {
            return m_Actor.PlayAction(NameInAir.c_str());
        }

        return m_Actor.PlayAction(Name.c_str());
    };

    m_Part = Next;
    m_bHasMet = false;
    m_bHasMetTarget = false;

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

void StateActionSequential::OnOwnHit(const CActor& Target, const DamageResult& Result, const DamageInfo& Hit)
{
    static constexpr int32_t kLastKindOfWeapon = 2; // 3 is magic

    if (Hit.m_Kind > kLastKindOfWeapon ||
        (!Result.Has(DamageResult_Life) && !Result.Has(DamageResult_GuardHeld) && !Result.Has(DamageResult_GuardEmpty)))
    {
        return;
    }

    m_bHasMet = true;
    m_bHasMetTarget = m_Actor.IsAimingAt(Target);
}

bool StateActionSequential::IsThere(uint8_t Exec, const Flags& Raised) const noexcept
{
    const MoveMode Mode = m_Actor.GetController().m_Mode;

    switch (Exec)
    {
    case Flags::Flag_MetExec:
        return m_bHasMet;

    case Flags::Flag_MetTargetExec:
        return m_bHasMetTarget;

    case Flags::Flag_RisesExec:
        return Mode == MoveMode::Jump;

    case Flags::Flag_FallsExec:
        return Mode == MoveMode::Fall && Raised.m_Number > m_Actor.GetRiseSpeed();

    case Flags::Flag_LandedExec:
        return m_Actor.HasLanded() || m_Actor.GetAirTime() <= 0.0f;

    default:
        break;
    }

    // None of the player's files names another button, or says for how long (measured).
    if (Raised.m_PartCount > 0 || (Raised.m_Button.Get() != nullptr && *Raised.m_Button.Get() != '\0'))
    {
        capgras::NotBuilt(0x14059A7E0, "states that wait for another button than their own, or for some time");
    }

    const ActorActionBody::WishButton Button = m_Actor.GetWishButton(GetWish());

    switch (Exec)
    {
    case Flags::Flag_PressedExec:
        return Button.m_bPressed;

    case Flags::Flag_HeldExec:
        return Button.m_bHeld;

    case Flags::Flag_ReleasedExec:
        return Button.m_bReleased || !Button.m_bHeld;

    default:
        return false;
    }
}

bool StateActionSequential::HasCondition(uint8_t Exec, uint8_t Flag) noexcept
{
    const Flags* const pFlag = m_Actor.GetFlag(Flag);

    if (pFlag == nullptr)
    {
        return false;
    }

    if (pFlag->m_Value < 0)
    {
        m_bHasMet = m_bHasMet && Exec != Flags::Flag_MetExec;
        m_bHasMetTarget = m_bHasMetTarget && Exec != Flags::Flag_MetTargetExec;
        m_Actor.LowerFlag(Flag);

        return false;
    }

    return IsThere(Exec, *pFlag);
}

std::optional<StateActionSequential::Part> StateActionSequential::FindNextPart(void) noexcept
{
    static constexpr uint8_t kFromExecToEnd = Flags::Flag_MetEnd - Flags::Flag_MetExec;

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

    if (m_Actor.HasFlag(Flags::Flag_GuardedExec_maybe) || m_Actor.HasFlag(Flags::Flag_GuardedExec_maybe + kFromExecToEnd))
    {
        capgras::NotBuilt(0x14059A630, "actions that go on by an event of the state that is not known (flags 16 and 28)");
    }

    for (uint8_t Exec = Flags::Flag_MetExec; Exec <= Flags::Flag_ReleasedExec; ++Exec)
    {
        const uint8_t End = Exec + kFromExecToEnd;

        if (HasCondition(Exec, End))
        {
            return Take(End, IsLast ? Part::None : Part::End);
        }

        if (!IsLast && HasCondition(Exec, Exec))
        {
            return Take(Exec, Part::Exec);
        }
    }

    if (!m_Actor.IsStateActionPlaying())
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
