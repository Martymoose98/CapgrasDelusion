#include "game/StateActionTalk.h"

#include "game/ActorPlayable.h"

namespace snow
{

using Flags = command::RaiseFlag;

StateActionTalk::StateActionTalk(ActorPlayable& Player, const CActor::Handle& Partner) noexcept
    : StateActionBase(Player), m_Player(Player), m_Partner(Partner)
{
}

void StateActionTalk::OnStart(void)
{
    m_Player.StandStill();
    m_Player.StopAction();
    m_Player.GetController().m_bMayNotJump = true;
    m_Player.GetController().m_BodyUse = BodyUse::State;
    m_Player.ClearMagic();
}

void StateActionTalk::OnEnd(void)
{
    m_Player.SetRootWayRate(0.0f, false);
    m_Player.SetRootTurnRate(0.0f);
}

void StateActionTalk::Ask(bool Speaks, bool Waits) noexcept
{
    m_Wanted = Speaks;
    m_bWaits = Waits;
}

bool StateActionTalk::MustGoOn(void) const noexcept { return m_Player.IsActionPlaying() && m_Player.HasFlag(Flags::Flag_MustGoOn); }

void StateActionTalk::Play(bool Speaks)
{
    m_Player.PlayAction(Speaks ? "talk_play" : "talk_stay");
    m_Now = Speaks;
}

bool StateActionTalk::Update(float /*Seconds*/)
{
    if (m_bIsOver && !MustGoOn())
    {
        return true;
    }

    if (!m_Now)
    {
        Play(m_Wanted.value_or(false));
        m_Wanted.reset();
    }

    if (!m_Wanted || MustGoOn() || (m_bWaits && m_Player.IsActionPlaying() && !m_Player.GetMotionWork().HasEnded()))
    {
        return false;
    }

    // A gesture goes on to its end, unless the action itself says that it may stop.
    if (!*m_Wanted && *m_Now && !m_Player.HasFlag(Flags::Flag_GestureMayStop))
    {
        return false;
    }

    if (*m_Wanted != *m_Now)
    {
        Play(*m_Wanted);
    }

    m_Wanted.reset();

    return false;
}

} // namespace snow
