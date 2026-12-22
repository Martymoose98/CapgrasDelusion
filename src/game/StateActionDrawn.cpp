#include "game/StateActionDrawn.h"

#include "game/ActorActionBody.h"
#include "game/ScriptCallbacks.h"
#include "game/ScriptState.h"

namespace snow
{

void StateActionDrawn::OnStart(void)
{
    static constexpr int32_t kSand = 4; // a material of the level

    ActionStateController& Controller = m_Actor.GetController();
    Controller.m_BodyUse = BodyUse::State;
    Controller.m_bMayNotJump = true;
    Controller.m_bStaysInPlace = true;
    m_Actor.StandStill();

    // Where the ground is, and no further.
    m_Actor.SetPosition(m_Ground.m_Point);
    m_Actor.PlayAction(m_Ground.m_Material == kSand ? "drawn_sand" : "drawn_water");

    ScriptValues Arguments;
    Arguments.Add(m_Ground.m_Number);
    ScriptCallbacks::GetInstance().Request("PlayerDrawnCallback", &Arguments);
}

void StateActionDrawn::OnEnd(void)
{
    m_Actor.SetRootWayRate(0.0f, false);
    m_Actor.SetRootTurnRate(0.0f);
}

} // namespace snow
