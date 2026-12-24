#include "game/StateActionCutScene.h"

#include "game/ActorActionBody.h"

namespace snow
{

void StateActionCutScene::OnStart(void)
{
    m_Actor.StandStill();
    m_Actor.StopAction();
    m_Actor.GetController().m_bMayNotJump = true;
    m_Actor.GetController().m_BodyUse = BodyUse::State;
    m_Actor.GetFace().SetInScene(true);
}

void StateActionCutScene::OnEnd(void)
{
    m_Actor.SetRootWayRate(0.0f, false);
    m_Actor.SetRootTurnRate(0.0f);
    m_Actor.GetFace().SetInScene(false);
}

} // namespace snow
