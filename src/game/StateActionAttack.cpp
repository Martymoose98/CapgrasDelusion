#include "game/StateActionAttack.h"

#include "game/ActorActionBody.h"

namespace snow
{

void StateActionAttack::OnStart(void)
{
    ActionStateController& Controller = m_Actor.GetController();
    Controller.m_BodyUse = BodyUse::State;
    Controller.m_AttackBefore = Controller.m_LastAttack;
    Controller.m_LastAttack = m_Key;

    if (m_Asked == Wish::Light || m_Asked == Wish::Heavy || m_Asked == Wish::Finisher)
    {
        m_Actor.SetWeaponInHand(true);
        Controller.StopDash();
    }

    // 0x1406C28C0 (read), for every state that a wish has begun.
    if (m_Actor.GetAirTime() > 0.0f)
    {
        ++Controller.m_AirCounts[static_cast<size_t>(m_Asked)];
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
