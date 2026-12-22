#include "game/CActorHumanNpc.h"

#include <memory>
#include <utility>

#include "capgras/Log.h"
#include "game/ActionTargets.h"
#include "game/ScriptCallbacks.h"

void CActorHumanNpc::OnRemove(void)
{
    ActionTargets::GetInstance().RemoveOf(GetHandle());
    CActorHuman::OnRemove();
}

/** @brief The place where the button works goes with them. A part of 0x14019C600 and 0x14019C3E0 (read). */
void CActorHumanNpc::HangTarget(float ShowDistance)
{
    static constexpr float kLeastPlayerFacing = 0.35f; // 0x140ACD6E0: the player has to look at them, more or less
    static constexpr float kReachUp = 1.0f;            // 0x140D4F090

    ActionTarget New;
    New.m_Id = ActionTarget::kNoId;
    New.m_Actor = GetHandle();
    New.m_Place = GetMatrix();
    New.m_ShowDistance = ShowDistance;
    New.m_Reach = m_TalkDistance;
    New.m_ReachUp = kReachUp;
    New.m_LeastPlayerFacing = kLeastPlayerFacing;
    New.m_bStaysAfterUse = true;
    ActionTargets::GetInstance().Add(New);
}

void CActorHumanNpc::SetTalk(int32_t Slot, int32_t Talk, float ShowDistance)
{
    if (Slot < 0 || Slot >= kTalkCount)
    {
        return;
    }

    m_Talks[static_cast<size_t>(Slot)] = Talk < 0 ? kNoTalk : Talk;
    m_TalkCallbacks[static_cast<size_t>(Slot)] = {};
    m_bIsBusy = false;

    if (Slot != 0)
    {
        return;
    }

    ActionTargets::GetInstance().RemoveOf(GetHandle());

    if (Talk >= 0)
    {
        HangTarget(ShowDistance);
    }
}

void CActorHumanNpc::SetTalkCallback(int32_t Slot, const TalkCallback& New, float ShowDistance)
{
    SetTalk(Slot, kNoTalk);

    if (Slot < 0 || Slot >= kTalkCount || New.m_Function.empty())
    {
        return;
    }

    m_TalkCallbacks[static_cast<size_t>(Slot)] = New;

    if (Slot == 0)
    {
        HangTarget(ShowDistance);
    }
}

int32_t CActorHumanNpc::GetTalk(int32_t Slot) const noexcept
{
    return Slot >= 0 && Slot < kTalkCount ? m_Talks[static_cast<size_t>(Slot)] : kNoTalk;
}

bool CActorHumanNpc::TakeSpokenTo(void) noexcept
{
    return std::exchange(m_bIsSpokenTo, false);
}

/**
 * @brief What is there beside all their states: it hears that a script takes over, and that it lets go. Class name from RTTI (vtable
 * 0x140B27FF8, its messages in 0x1402FE7A0, read in parts). Not built: talks and the messages of who comes near.
 */
class CGlobalState_H_NPC final : public CState<CActorVehicle>
{
public:
    explicit CGlobalState_H_NPC(CStateMachine<CActorVehicle>& Wishes) noexcept : m_Wishes(Wishes) {}

    bool Execute(CActorVehicle& /*Who*/, float /*Seconds*/) override { return false; }

    bool HandleMessage(CActorVehicle& /*Who*/, const StateMessage& Message) override
    {
        switch (Message.m_Number)
        {
        case StateMessage::kStartScript:
            m_Wishes.SetCurrent(std::make_unique<CStateScript_Human>());
            return true;

        case StateMessage::kEndScript:
            capgras::NotBuilt(0x1401EE980, "what people do by themselves: they stand");
            m_Wishes.SetCurrent(nullptr);
            return true;

        default:
            return false;
        }
    }

private:
    CStateMachine<CActorVehicle>& m_Wishes;
};

CActorHumanNpc::CActorHumanNpc(void) : m_Wishes(*this)
{
    SetKind(Kind_Person);
    m_Radius = 0.5f;
    m_HitRadius = 0.5f;
    m_WaistOffset = { 0.0f, 1.0f, 0.0f };
    m_Wishes.SetGlobal(std::make_unique<CGlobalState_H_NPC>(m_Wishes));
}

void CActorHumanNpc::StandIdly(void)
{
    if (!PlayIndexAndStop(m_Standing, {}))
    {
        CActorHuman::StandIdly();
    }
}

bool CActorHumanNpc::ExecuteFourth(float Seconds)
{
    m_Wishes.Execute(Seconds);

    const bool Stays = CActorHuman::ExecuteFourth(Seconds);
    m_HeadLook.Choose(Seconds, GetPartPlace(ModelParts::Number_Head));

    return Stays;
}

void CActorHumanNpc::UpdateModel(float Seconds)
{
    m_Wishes.LastUpdate(Seconds);
    CActorHuman::UpdateModel(Seconds);
}

int32_t CActorHumanNpc::HandleMessage(const ActorMessage& Message)
{
    if (Message.m_Number == ActorMessage::kUsed)
    {
        m_bIsSpokenTo = true;
        return 1;
    }

    return CActorHuman::HandleMessage(Message);
}
