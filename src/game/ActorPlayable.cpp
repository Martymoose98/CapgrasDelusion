#include "game/ActorPlayable.h"

#include <algorithm>
#include <memory>
#include <utility>

#include "capgras/Log.h"
#include "game/CCamera.h"
#include "game/CScriptMan.h"
#include "game/PlayableManager.h"
#include "game/StateActionDrawn.h"
#include "game/StateActionEvent.h"

namespace snow
{

static constexpr const char* kSides[] = { "f", "b", "l", "r" };

ActorPlayable::ActorPlayable(void)
{
    static constexpr float kKilograms = 70.0f; // in 0x1406CC840

    SetKind(Kind_Player);
    m_Weight = kKilograms;
}

void ActorPlayable::SetSeed(const PlayerSeed& Seed)
{
    m_PlayerNumber = Seed.m_Number;
    GetMotionWork().CollectNames();
    capgras::NotBuilt(0x1406C40A0, "the book, weapons, feet that find the ground");
}

bool ActorPlayable::AreHandsFree(void) const noexcept
{
    static constexpr uint32_t kPaused = 0x1;

    return !IsLedByScript() && (CScriptMan::GetInstance().GetPause() & kPaused) == 0;
}

void ActorPlayable::PrepareExecute(float Seconds)
{
    m_NoJumpSeconds = std::max(m_NoJumpSeconds - Seconds, 0.0f);
    m_ForbiddenNow = m_ForbiddenByScript | (m_NoJumpSeconds > 0.0f ? Forbidden_Jump | Forbidden_SecondJump : 0u);
    m_Hands = AreHandsFree() ? m_Input : PlayerInput();

    SetRawStick(m_Hands.m_Move);
    SetStick(TurnByCamera(CameraManager::GetInstance().GetMatrix(), m_Hands.m_Move));
    ActorActionBody::PrepareExecute(Seconds);
}

void ActorPlayable::UpdateModel(float Seconds)
{
    if (m_bIsForcedToStay)
    {
        DropWay();
    }

    ActorActionBody::UpdateModel(Seconds);
}

void ActorPlayable::SetForbiddenByScript(uint32_t Actions, bool IsForbidden) noexcept
{
    m_ForbiddenByScript = IsForbidden ? m_ForbiddenByScript | Actions : m_ForbiddenByScript & ~Actions;
}

bool ActorPlayable::CanJumpAgain(void) const noexcept
{
    return !IsForbidden(Forbidden_Jump | Forbidden_SecondJump) && ActorActionBody::CanJumpAgain();
}

std::optional<int32_t> ActorPlayable::GetScriptSpeedMode(void) const noexcept
{
    return IsLedByScript() ? std::optional(m_ScriptAction.m_SpeedMode) : std::nullopt;
}

void ActorPlayable::DoForScript(ScriptAction Action)
{
    static constexpr float kNoJumpSeconds = 0.3f; // the button that ends a talk must not make the player jump

    if (dynamic_cast<const StateActionDrawn*>(GetState()) != nullptr)
    {
        return;
    }

    m_NoJumpSeconds = Action.m_Kind == ScriptAction::Kind::None && IsLedByScript() ? kNoJumpSeconds : m_NoJumpSeconds;
    Action.m_SpeedMode = m_NextSpeedMode != 0 ? m_NextSpeedMode : Action.m_SpeedMode;
    Action.m_Arrival = m_NextArrival != ScriptAction::Arrival::OnTheSpot ? m_NextArrival : Action.m_Arrival;
    Action.m_Ignored = m_NextIgnored >= 0.0f ? m_NextIgnored : Action.m_Ignored;
    m_NextSpeedMode = 0;
    m_NextArrival = ScriptAction::Arrival::OnTheSpot;
    m_NextIgnored = -1.0f;

    if (m_ScriptAction.m_Kind == ScriptAction::Kind::Look && Action.m_Kind != ScriptAction::Kind::Look &&
        Action.m_Kind != ScriptAction::Kind::None)
    {
        m_WaitingAction = std::move(Action);
        return;
    }

    m_ScriptAction = std::move(Action);

    if (!IsLedByScript())
    {
        return;
    }

    if (auto* const pEvent = dynamic_cast<StateActionEvent*>(GetState()))
    {
        pEvent->Begin();
        return;
    }

    RequestState(std::make_unique<StateActionEvent>(*this));
    ChangeState();
}

void ActorPlayable::EndScriptMode(void) noexcept
{
    DoForScript({});
    m_WaitingAction.reset();
}

/** @brief 0x1406B75E0 (read). */
bool ActorPlayable::TakeNextScriptAction(void)
{
    if (!m_WaitingAction.has_value())
    {
        return false;
    }

    m_ScriptAction = std::move(*m_WaitingAction);
    m_WaitingAction.reset();

    return true;
}

/** @brief Tells the script, once. What it asks for then may already be the next action. */
void ActorPlayable::FinishScriptAction(void)
{
    if (const std::function<void(void)> OnDone = std::exchange(m_ScriptAction.m_OnDone, nullptr))
    {
        OnDone();
    }
}

float ActorPlayable::GetDeadlyFall(void) const noexcept
{
    static constexpr float kDeadlyFall = 80.0f;

    return kDeadlyFall;
}

void ActorPlayable::OnDeadlyFall(void) { capgras::NotBuilt(0x1406CB040, "a player who has fallen too deep: StateActionDamage 9"); }

void ActorPlayable::OnDeadlyGround(const CollisionHit& Ground)
{
    if (dynamic_cast<const StateActionDrawn*>(GetState()) == nullptr && CScriptMan::GetInstance().GetPause() == 0)
    {
        RequestState(std::make_unique<StateActionDrawn>(*this, Ground));
    }
}

std::string ActorPlayable::GetDash(void) const { return IsFastDash() ? "dash2_" : "dash_"; }

std::string ActorPlayable::GetStandAction(void) const { return "stay"; }

std::string ActorPlayable::GetWalkAction(int32_t Side, bool Begins) const
{
    return std::string("walk_") + kSides[Side] + (Begins ? "_begin" : "");
}

std::string ActorPlayable::GetRunAction(int32_t Side, bool Begins) const
{
    return std::string("run_") + kSides[Side] + (Begins ? "_begin" : "");
}

std::string ActorPlayable::GetDashAction(int32_t Side, bool Begins) const { return GetDash() + kSides[Side] + (Begins ? "_begin" : ""); }

std::string ActorPlayable::GetBrakeAction(int32_t Side) const
{
    const ActionStateController& Controller = GetController();
    const std::string Named = kSides[Side];

    if (Controller.m_bLandsGoingOn && Controller.m_JumpedFrom == MoveKind::Dash)
    {
        return GetDash() + "land_accel_end";
    }

    if (Controller.m_bLandsGoingOn)
    {
        const std::string Land = Controller.m_JumpedFrom == MoveKind::Walk ? "walk_land_accel" : "move_land_accel";

        return Land + (Side != ActionStateController::kFront ? "_" + Named : "") + "_end";
    }

    if (Controller.m_bDashes)
    {
        return GetDash() + Named + "_end";
    }

    // Whoever walks but still has the speed of running stops like a runner.
    const bool Ran = Controller.m_Mode == MoveMode::Run ||
                     (Controller.m_Mode == MoveMode::Walk && GetRunnerSpec().m_Walk.m_Speed < tp::K_MATH::GetLength(GetSpeedVector()));

    return Ran ? "run_" + Named + (Controller.m_bIsBeginning ? "_end_odd" : "_end") : "walk_" + Named + "_end";
}

std::string ActorPlayable::GetStart(MoveKind From) const
{
    return From == MoveKind::None ? "stay_" : From == MoveKind::Dash ? GetDash() : "move_";
}

std::string ActorPlayable::GetJumpAction(MoveKind From, bool Begins) const { return GetStart(From) + "jump" + (Begins ? "_begin" : ""); }

std::string ActorPlayable::GetSecondJumpAction(MoveKind From) const { return GetStart(From) + "double_jump"; }

std::string ActorPlayable::GetFallAction(MoveKind From) const
{
    return GetStart(From) + (GetController().m_bFallsDeep ? "highfall" : "fall");
}

std::string ActorPlayable::GetLandAction(MoveKind From, int32_t Side, bool GoesOn) const
{
    const bool IsDeep = GetController().m_bFallsDeep;
    const std::string Start = From == MoveKind::Walk && GoesOn && !IsDeep ? "walk_" : GetStart(From);
    const std::string End = Side != ActionStateController::kFront ? std::string("_") + kSides[Side] : std::string();

    return Start + (IsDeep ? "highland" : GoesOn ? "land_accel" : "land") + End;
}

} // namespace snow
