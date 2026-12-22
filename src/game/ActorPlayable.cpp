#include "game/ActorPlayable.h"

#include "capgras/Log.h"
#include "game/CCamera.h"
#include "game/PlayableManager.h"

namespace snow
{

static constexpr const char* kSides[] = { "f", "b", "l", "r" };

ActorPlayable::ActorPlayable(void) { SetKind(Kind_Player); }

void ActorPlayable::SetSeed(const PlayerSeed& Seed)
{
    m_PlayerNumber = Seed.m_Number;
    GetMotionWork().CollectNames();
    capgras::NotBuilt(0x1406C40A0, "the book, weapons, feet that find the ground");
}

void ActorPlayable::PrepareExecute(float Seconds)
{
    SetRawStick(m_Input.m_Move);
    SetStick(TurnByCamera(CameraManager::GetInstance().GetMatrix(), m_Input.m_Move));
    ActorActionBody::PrepareExecute(Seconds);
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
