#include "game/CActorHumanNpc.h"

#include <utility>

#include "game/ActionTargets.h"
#include "game/CollisionWorld.h"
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

bool CActorHumanNpc::ExecuteThird(float /*Seconds*/)
{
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

void CActorHumanNpc::SetViews(const ViewCone& Inner, const ViewCone& Outer) noexcept
{
    static constexpr float kLeastMore = 2.0f; // 0x140D4F098

    m_InnerView = Inner;
    m_OuterView = Outer;
    m_OuterView.m_Distance = 2.0f * Inner.m_Distance +
                             (Outer.m_Distance > Inner.m_Distance ? Outer.m_Distance - Inner.m_Distance : kLeastMore);
}

/** @brief From head to head, and no wall between. 0x1402B0020 (read). */
bool CActorHumanNpc::Sees(const CActorModelBase& Other, const ViewCone& View) const
{
    static constexpr uint32_t kWalls = 2; // of the groups of the level, as 0x140351FE0 asks

    const tp::K_MATH::CMatrix Head = GetHeadPlace();
    const tp::K_MATH::CVector Place = Other.GetHeadPlace().GetColumn(tp::K_MATH::kTranslationColumn);

    return View.Contains(Head, Place) &&
           !CollisionWorld::GetInstance().CheckLine(Head.GetColumn(tp::K_MATH::kTranslationColumn), Place, kWalls).m_bHit;
}

bool CActorHumanNpc::LookFor(const CActorModelBase& Player)
{
    bool HasJustNoticed = false;

    if (Sees(Player, m_InnerView))
    {
        HasJustNoticed = !m_bHasNoticed && m_bIsAware;
        m_bHasNoticed = true;
    }

    m_bIsAware = Sees(Player, m_OuterView);
    m_bHasNoticed = m_bHasNoticed && m_bIsAware;

    return HasJustNoticed;
}

/** @brief Its motion for talking, and the lips on the channel above. A part of 0x1401EF2D0 (read). */
void CActorHumanNpc::TalkWith(void)
{
    if (m_Talking != tp::mot::MotionPackages::kNoMotion)
    {
        PlayOnce(*this, m_Talking, true);
    }

    if (const int32_t Lips = GetMotion().Find("_facial_lip_ad"); Lips != tp::mot::MotionPackages::kNoMotion)
    {
        tp::mot::MotionOrder Order;
        Order.m_Motion = Lips;
        Order.m_bLoops = true;
        Order.m_Start = tp::mot::MotionOrder::Start::GoOn;
        Play(kFaceChannel, Order);
    }
}

void CActorHumanNpc::StopTalking(void)
{
    if (m_Standing != tp::mot::MotionPackages::kNoMotion)
    {
        PlayOnce(*this, m_Standing, true);
    }

    if (tp::mot::MotionChannel* const pFace = GetMotion().GetChannel(kFaceChannel))
    {
        pFace->Reset();
    }
}

int32_t CActorHumanNpc::HandleMessage(const ActorMessage& Message)
{
    // A motion that a script has asked for goes before.
    if (Message.m_Number == ActorMessage::kTalksWith || Message.m_Number == ActorMessage::kTalkIsOver)
    {
        const bool OnlyLooks = Message.m_Value != 0;

        if (!OnlyLooks && !m_bWaitsForEnd)
        {
            Message.m_Number == ActorMessage::kTalksWith ? TalkWith() : StopTalking();
        }

        return 1;
    }

    if (Message.m_Number == ActorMessage::kUsed)
    {
        m_bIsSpokenTo = true;
        return 1;
    }

    return CActorModelBase::HandleMessage(Message);
}
