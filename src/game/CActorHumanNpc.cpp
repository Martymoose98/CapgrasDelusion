#include "game/CActorHumanNpc.h"

#include <utility>

#include "game/ActionTargets.h"
#include "game/ScriptCallbacks.h"

void CActorHumanNpc::OnRemove(void)
{
    ActionTargets::GetInstance().RemoveOf(GetHandle());
    CActorModelBase::OnRemove();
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

/** @brief One motion from its beginning. */
static void PlayOnce(CActorModelBase& Actor, int32_t Motion, bool Loops)
{
    static constexpr float kBlendSeconds = 0.25f; // ours

    tp::mot::MotionOrder Order;
    Order.m_Motion = Motion;
    Order.m_bLoops = Loops;
    Order.m_BlendTime = kBlendSeconds;
    Actor.Play(0, Order);
}

void CActorHumanNpc::PlayForScript(int32_t Motion, int32_t Count, const char* pFunction)
{
    m_ScriptMotion = Motion;
    m_ScriptCount = Count;
    m_ScriptFunction = pFunction;
    m_bWaitsForEnd = Count != 0;

    if (Motion != tp::mot::MotionPackages::kNoMotion)
    {
        PlayOnce(*this, Motion, Count == 0);
    }
}

void CActorHumanNpc::SetScriptMode(bool IsOn)
{
    if (std::exchange(m_bIsInScriptMode, IsOn) && !IsOn && m_Standing != tp::mot::MotionPackages::kNoMotion)
    {
        m_bWaitsForEnd = false;
        PlayOnce(*this, m_Standing, true);
    }
}

bool CActorHumanNpc::ExecuteThird(float Seconds)
{
    m_HeadLook.Choose(Seconds, GetPartPlace(ModelParts::Number_Head));

    if (!m_bWaitsForEnd || (m_ScriptMotion != tp::mot::MotionPackages::kNoMotion && !GetMotion().GetChannel(0)->HasEnded()))
    {
        return true;
    }

    if (m_ScriptCount > 1 && m_ScriptMotion != tp::mot::MotionPackages::kNoMotion)
    {
        --m_ScriptCount;
        PlayOnce(*this, m_ScriptMotion, false);

        return true;
    }

    m_bWaitsForEnd = false;

    if (m_ScriptCount > 0 && m_Standing != tp::mot::MotionPackages::kNoMotion)
    {
        PlayOnce(*this, m_Standing, true);
    }

    if (!m_ScriptFunction.empty())
    {
        ScriptCallbacks::GetInstance().Request(m_ScriptFunction.c_str());
    }

    return true;
}

int32_t CActorHumanNpc::HandleMessage(const ActorMessage& Message)
{
    if (Message.m_Number == ActorMessage::kUsed)
    {
        m_bIsSpokenTo = true;
        return 1;
    }

    return CActorModelBase::HandleMessage(Message);
}
