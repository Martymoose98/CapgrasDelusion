#include "game/FightCommands.h"

#include "game/ActorActionBody.h"
#include "game/GameSpeed.h"

namespace snow
{

using Executor = tp::fwk::ActionCommandExecutorBase;
using tp::fwk::ActionCommand;

static ActorActionBody& GetActor(const Executor& Runs) noexcept
{
    return static_cast<const ActionCommandExecutor&>(Runs).GetActor();
}

static void SetCancel(Executor& Runs, const ActionCommand& Command)
{
    using Scope = command::SetCancel::Scope;

    const auto& New = Command.As<command::SetCancel>();

    if (New.m_What > static_cast<uint8_t>(ActionCancel::What::Everything))
    {
        return;
    }

    ActionCancel& Cancel = GetActor(Runs).GetController().m_Cancel;
    const auto What = static_cast<ActionCancel::What>(New.m_What);
    const auto By = static_cast<ActionCancel::By>(New.m_By);

    if (New.m_Scope == Scope::Action)
    {
        Cancel.SetForAction(What, By, New.m_bValue != 0);
    }
    else if (New.m_Scope == Scope::State)
    {
        Cancel.Set(What, By, New.m_bValue != 0);
    }
}

static void StartHit(Executor& Runs, const ActionCommand& Command)
{
    GetActor(Runs).GetHits().Add(Command.As<command::DamageHit>());
}

static void EndHit(Executor& Runs, const ActionCommand& Command)
{
    GetActor(Runs).GetHits().End(Command.As<command::EndDamageHit>().m_Id);
}

static void SetSpeedBySwingLevel(Executor& Runs, const ActionCommand& Command)
{
    ActorActionBody& Actor = GetActor(Runs);
    Actor.GetMotionWork().SetSpeed(Command.As<command::MotionSpeedBySwingLevel>().m_Speeds[Actor.GetSwingLevel()]);
}

static void SetGravity(Executor& Runs, const ActionCommand& Command)
{
    GetActor(Runs).SetRate(Rate::Gravity, Command.As<command::GravityControl>().m_Rate);
}

static void SetHitStatus(Executor& Runs, const ActionCommand& Command)
{
    const auto& New = Command.As<command::DamageHitStatus>();

    if (New.m_Scope < command::DamageHitStatus::Scope::Nothing)
    {
        GetActor(Runs).GetHitStatus().Set(New);
    }
}

static void ReserveGroundBlood(Executor& Runs, const ActionCommand& Command)
{
    GetActor(Runs).GetGroundBlood().Set(Command.As<command::ReserveGroundBlood>());
}

static void Rotate(Executor& Runs, const ActionCommand& Command)
{
    GetActor(Runs).StartTargetTurn(Command.As<command::RotateToActionTarget>());
}

static void StopForHit(Executor& /*Executor*/, const ActionCommand& Command)
{
    const auto& Stop = Command.As<command::StopForHit>();
    HitStop::GetInstance().Start({ Stop.m_Seconds, Stop.m_OtherSeconds, Stop.m_Rate, Stop.m_OtherRate, 0.0f, Stop.m_Unknown14, Stop.m_bAlways },
                                 nullptr);
}

static void SetGameSpeed(Executor& /*Executor*/, const ActionCommand& Command)
{
    const auto& Speed = Command.As<command::SetGameSpeed>();

    if (Speed.m_Until <= static_cast<uint8_t>(GameSpeed::Until::State))
    {
        GameSpeed::GetInstance().Start(Speed.m_Rate, Speed.m_Seconds, static_cast<GameSpeed::Until>(Speed.m_Until));
    }
}

/** @brief 0x140677FB0 (read). */
static void JoinHands(Executor& Runs, const ActionCommand& Command)
{
    GetActor(Runs).TellMagic(Command.As<command::JoinHands>());
}

/** @brief 0x140677EF0 (read). */
static void StrikeWithHand(Executor& Runs, const ActionCommand& Command)
{
    GetActor(Runs).TellMagic(Command.As<command::StrikeWithHand>());
}

void AddFightHandlers(std::span<Executor::Handler> Handlers) noexcept
{
    Handlers[command::MotionSpeedBySwingLevel::kType] = &SetSpeedBySwingLevel;
    Handlers[command::GravityControl::kType] = &SetGravity;
    Handlers[command::DamageHitStatus::kType] = &SetHitStatus;
    Handlers[command::RotateToActionTarget::kType] = &Rotate;
    Handlers[command::ReserveGroundBlood::kType] = &ReserveGroundBlood;
    Handlers[command::SetCancel::kType] = &SetCancel;
    Handlers[command::DamageHit::kType] = &StartHit;
    Handlers[command::EndDamageHit::kType] = &EndHit;
    Handlers[command::StopForHit::kType] = &StopForHit;
    Handlers[command::SetGameSpeed::kType] = &SetGameSpeed;
    Handlers[command::JoinHands::kType] = &JoinHands;
    Handlers[command::StrikeWithHand::kType] = &StrikeWithHand;
}

bool RaiseFightFlag(ActorActionBody& Actor, const command::RaiseFlag& Raised) noexcept
{
    using Flags = command::RaiseFlag;

    static constexpr int32_t kLastDodgeSide = 4;

    ActionStateController& Controller = Actor.GetController();

    switch (Raised.m_Flag)
    {
    case Flags::Flag_KeepsWishes:
        Actor.KeepWishes(true);
        break;

    case Flags::Flag_ForgetsWishes:
        Actor.KeepWishes(false);

        if (Raised.m_Value < 0)
        {
            Actor.ForgetWishes();
        }

        break;

    case Flags::Flag_OutOfJump:
        Controller.m_bOutOfJump = true;
        break;

    case Flags::Flag_NotOutOfJump:
        Controller.m_bOutOfJump = false;
        break;

    case Flags::Flag_GuardUp:
    case Flags::Flag_GuardDown:
        Controller.m_bGuardIsUp = Raised.m_Flag == Flags::Flag_GuardUp;
        break;

    case Flags::Flag_GuardGoesOn:
    case Flags::Flag_GuardBeginsAnew:
        Controller.m_bGuardGoesOn = Raised.m_Flag == Flags::Flag_GuardGoesOn;
        break;

    case Flags::Flag_GuardsInTime:
    case Flags::Flag_GuardsTooLate:
        Controller.m_bGuardsInTime = Raised.m_Flag == Flags::Flag_GuardsInTime;
        break;

    case Flags::Flag_StopsTime:
    case Flags::Flag_PushesAttacker:
    case Flags::Flag_NoLadderJump:
        Actor.TellState(Raised.m_Flag);
        break;

    case Flags::Flag_OutOfDodge:
        Controller.m_bOutOfDodge = true;
        Controller.m_DodgeSide = Raised.m_Value >= 0 && Raised.m_Value < kLastDodgeSide ? Raised.m_Value : kLastDodgeSide;
        break;

    case Flags::Flag_NotOutOfDodge:
        Controller.m_bOutOfDodge = false;
        Controller.m_DodgeSide = 0;
        break;

    case Flags::Flag_ActsAsUsual:
        Controller.m_bActsAsUsual = true;
        break;

    case Flags::Flag_KeepsTarget:
    case Flags::Flag_ForgetsTarget:
        Actor.KeepTarget(Raised.m_Flag == Flags::Flag_KeepsTarget);
        break;

    case Flags::Flag_Magic135:
    case Flags::Flag_MagicShoots:
    case Flags::Flag_Magic137:
    case Flags::Flag_LanceFlies:
    case Flags::Flag_Magic140:
        Actor.TellMagic(Raised.m_Flag, Raised.m_Number);
        break;

    case Flags::Flag_ChargeMayTurn:
    case Flags::Flag_TakesItem:
        Actor.TellState(Raised.m_Flag);
        break;

    default:
        return false;
    }

    return true;
}

} // namespace snow
