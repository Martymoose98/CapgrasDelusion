#include "game/StateActionAttack.h"

#include "game/ActorActionBody.h"

namespace snow
{

void StateActionAttack::OnStart(void)
{
    static constexpr int32_t kStrikes = 229; // to the scripts, for each blow of a weapon

    ActionStateController& Controller = m_Actor.GetController();
    TakeBody();
    Controller.m_bActsAsUsual = false;
    Controller.m_AttackBefore = Controller.m_LastAttack;
    Controller.m_LastAttack = m_Key;

    Controller.m_bIsMagicAction = m_Asked >= Wish::FirstMagic && m_Asked <= Wish::LastMagic;

    if (Controller.m_bIsMagicAction)
    {
        m_Actor.OnMagicAction(m_Asked, true);
    }

    if (m_Asked == Wish::Light || m_Asked == Wish::Heavy || m_Asked == Wish::Finisher)
    {
        m_Actor.SetWeaponInHand(true);
        Controller.StopDash();
        m_Actor.TellScripts(kStrikes);
    }

    StateActionSequential::OnStart();
}

void StateActionAttack::OnEnd(void)
{
    ActionStateController& Controller = m_Actor.GetController();

    if (m_Asked >= Wish::FirstMagic && m_Asked <= Wish::LastMagic)
    {
        m_Actor.OnMagicAction(m_Asked, false);
    }

    Controller.m_LastAttack = {};
    Controller.m_AttackBefore = {};
    Controller.m_bIsMagicAction = false;
}

} // namespace snow
