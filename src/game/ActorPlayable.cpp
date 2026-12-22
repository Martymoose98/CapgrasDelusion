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
    SetStick(TurnByCamera(CameraManager::GetInstance().GetMatrix(), m_Input.m_Move));
    ActorActionBody::PrepareExecute(Seconds);
}

std::string ActorPlayable::GetStandAction(void) const { return "stay"; }

std::string ActorPlayable::GetWalkAction(int32_t Side, bool Begins) const
{
    return std::string("walk_") + kSides[Side] + (Begins ? "_begin" : "");
}

std::string ActorPlayable::GetRunAction(int32_t Side, bool Begins) const
{
    return std::string("run_") + kSides[Side] + (Begins ? "_begin" : "");
}

std::string ActorPlayable::GetBrakeAction(int32_t Side) const
{
    const ActionStateController& Controller = GetController();
    const std::string Named = kSides[Side];

    if (Controller.m_bLandsGoingOn)
    {
        const std::string Land = Controller.m_JumpedFrom == MoveKind::Walk ? "walk_land_accel" : "move_land_accel";

        return Land + (Side != ActionStateController::kFront ? "_" + Named : "") + "_end";
    }

    // Whoever walks but still has the speed of running stops like a runner.
    const bool Ran = Controller.m_Mode == MoveMode::Run ||
                     (Controller.m_Mode == MoveMode::Walk && GetRunnerSpec().m_Walk.m_Speed < tp::K_MATH::GetLength(GetSpeedVector()));

    return Ran ? "run_" + Named + (Controller.m_bIsBeginning ? "_end_odd" : "_end") : "walk_" + Named + "_end";
}

std::string ActorPlayable::GetJumpAction(MoveKind From, bool Begins) const
{
    return std::string(From == MoveKind::None ? "stay_jump" : "move_jump") + (Begins ? "_begin" : "");
}

std::string ActorPlayable::GetSecondJumpAction(MoveKind From) const
{
    return From == MoveKind::None ? "stay_double_jump" : "move_double_jump";
}

std::string ActorPlayable::GetFallAction(MoveKind From) const
{
    return std::string(From == MoveKind::None ? "stay_" : "move_") + (GetController().m_bFallsDeep ? "highfall" : "fall");
}

std::string ActorPlayable::GetLandAction(MoveKind From, int32_t Side, bool GoesOn) const
{
    const bool IsDeep = GetController().m_bFallsDeep;
    const std::string Start = From == MoveKind::None ? "stay_" : From == MoveKind::Walk && GoesOn && !IsDeep ? "walk_" : "move_";
    const std::string End = Side != ActionStateController::kFront ? std::string("_") + kSides[Side] : std::string();

    return Start + (IsDeep ? "highland" : GoesOn ? "land_accel" : "land") + End;
}

} // namespace snow
