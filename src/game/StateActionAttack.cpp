#include "game/StateActionAttack.h"

#include "game/ActorActionBody.h"

namespace snow
{

void StateActionAttack::OnStart(void)
{
    ActionStateController& Controller = m_Actor.GetController();
    TakeBody();
    Controller.m_AttackBefore = Controller.m_LastAttack;
    Controller.m_LastAttack = m_Key;

    if (m_Asked == Wish::Light || m_Asked == Wish::Heavy || m_Asked == Wish::Finisher)
    {
        m_Actor.SetWeaponInHand(true);
        Controller.StopDash();
    }

    StateActionSequential::OnStart();
}

void StateActionAttack::OnEnd(void)
{
    ActionStateController& Controller = m_Actor.GetController();
    Controller.m_LastAttack = {};
    Controller.m_AttackBefore = {};
}

} // namespace snow
