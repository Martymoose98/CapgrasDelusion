#include "game/StateActionMagicCharge.h"

#include <string>

#include "game/ActionCommands.h"
#include "game/ActorPlayable.h"

namespace snow
{

void StateActionMagicCharge::OnStart(void)
{
    using By = ActionCancel::By;
    using What = ActionCancel::What;

    ActionStateController& Controller = m_Actor.GetController();
    Controller.m_BodyUse = BodyUse::State;
    Controller.m_Cancel.Set(What::Everything, By::Both, true);

    for (const What Moving : { What::Move, What::Fall, What::Jump, What::OnGround })
    {
        Controller.m_Cancel.Set(Moving, By::Both, false);
    }

    m_bMayTurn = false;
    Play(Pose::Begin);
}

void StateActionMagicCharge::Play(Pose Next)
{
    static constexpr const char* kPoses[] = { "_charge_begin", "_charge_stay", "_charge_rotate_l", "_charge_rotate_r" };

    m_Pose = Next;
    m_Actor.PlayAction((std::string(ActorPlayable::GetWordOfMagic(m_Which)) + kPoses[static_cast<size_t>(Next)]).c_str());
}

void StateActionMagicCharge::HandleFlag(uint8_t Flag) { m_bMayTurn = m_bMayTurn || Flag == command::RaiseFlag::Flag_ChargeMayTurn; }

bool StateActionMagicCharge::Update(float /*Seconds*/)
{
    static constexpr float kLeastTurn = 0.1f; // radians a second

    const auto* const pPlayer = dynamic_cast<const ActorPlayable*>(&m_Actor);
    const ActionMagicBase* const pMagic = pPlayer != nullptr ? pPlayer->GetMagic().Find(m_Which) : nullptr;
    const MoveMode Mode = m_Actor.GetController().m_Mode;
    const bool Stands = Mode == MoveMode::Stand || Mode == MoveMode::Brake || Mode == MoveMode::Land;

    if (!Stands || pMagic == nullptr || pMagic->GetState() != ActionMagicBase::State::Held)
    {
        return true;
    }

    Pose Next = Pose::Stay;

    if (m_Pose == Pose::Begin)
    {
        const bool GoesOn = m_Actor.IsStateActionPlaying();
        m_bMayTurn = m_bMayTurn || !GoesOn;
        Next = GoesOn ? Pose::Begin : Pose::Stay;
    }

    if (const float Turn = m_Actor.GetTurnRate(); m_bMayTurn && (Turn > kLeastTurn || Turn < -kLeastTurn))
    {
        Next = Turn > 0.0f ? Pose::TurnLeft : Pose::TurnRight;
    }

    if (Next != m_Pose)
    {
        Play(Next);
    }

    return false;
}

} // namespace snow
