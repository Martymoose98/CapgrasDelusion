#include "game/StateActionGlobal.h"

#include <utility>

#include "capgras/Log.h"
#include "game/ActorActionBody.h"

namespace snow
{

using Flags = command::RaiseFlag;

static constexpr uint16_t ToBit(MoveMode Mode) noexcept { return static_cast<uint16_t>(1u << static_cast<int32_t>(Mode)); }

bool StateActionGlobal::HasBody(void) const noexcept { return m_Actor.GetController().m_BodyUse != BodyUse::State; }

bool StateActionGlobal::IsPlaying(const char* Name) const noexcept { return HasBody() && m_Actor.IsActionPlaying(Name); }

MoveKind StateActionGlobal::GetGroundKind(void) const noexcept
{
    return m_Actor.GetController().m_bDashes ? MoveKind::Dash : m_Actor.GetMoveKind(false);
}

void StateActionGlobal::SetMode(MoveMode Mode) noexcept
{
    ActionStateController& Controller = m_Actor.GetController();

    if (Controller.m_Mode != Mode)
    {
        Controller.m_ModeTime = 0.0f;
        Controller.m_PreviousMode = Controller.m_Mode;
    }

    Controller.m_Mode = Mode;
}

void StateActionGlobal::Play(const std::string& Name)
{
    if (HasBody() && !Name.empty() && !m_Actor.PlayModeAction(Name))
    {
        capgras::Log("the player has no action %s", Name.c_str());
    }
}

void StateActionGlobal::StartStand(bool Anew)
{
    ActionStateController& Controller = m_Actor.GetController();
    const std::string Name = m_Actor.GetStandAction();
    const std::string Played = m_Actor.GetModeAction(Name);

    if (Anew || Controller.m_Mode != MoveMode::Stand || (!IsPlaying(Played.c_str()) && !IsPlaying()))
    {
        Play(Name);
    }

    Controller.StopDash();
    Controller.m_bHasJumpedTwice = false;
    Controller.m_bFallsDeep = false;
    Controller.m_bLandsGoingOn = false;
    Controller.m_bIsBeginning = false;
    SetMode(MoveMode::Stand);
}

void StateActionGlobal::StartWalk(int32_t Side, bool Anew, bool Begins)
{
    ActionStateController& Controller = m_Actor.GetController();
    const bool WasMoving = Controller.m_Mode == MoveMode::Walk || Controller.m_Mode == MoveMode::Run;
    const bool GoesOn = WasMoving && !Anew && !Begins && IsPlaying() && Controller.m_Mode == MoveMode::Walk && Controller.m_Side == Side;

    if (!GoesOn)
    {
        Play(m_Actor.GetWalkAction(Side, Begins));
        Controller.m_bIsBeginning = Begins && HasBody();
    }

    Controller.StopDash();
    Controller.m_bHasJumpedTwice = false;
    Controller.m_bFallsDeep = false;
    Controller.m_bLandsGoingOn = false;
    SetMode(MoveMode::Walk);
    Controller.m_Side = Side;
}

void StateActionGlobal::StartRun(int32_t Side, bool Anew, bool Begins)
{
    ActionStateController& Controller = m_Actor.GetController();
    const bool GoesOn = Controller.m_Mode == MoveMode::Run && !Anew && !Begins && IsPlaying() && Controller.m_Side == Side;

    if (!GoesOn)
    {
        Play(m_Actor.GetRunAction(Side, Begins));
        Controller.m_bIsBeginning = Begins && HasBody();
    }

    Controller.StopDash();
    Controller.m_bHasJumpedTwice = false;
    Controller.m_bFallsDeep = false;
    Controller.m_bLandsGoingOn = false;
    SetMode(MoveMode::Run);
    Controller.m_Side = Side;
}

void StateActionGlobal::StartDash(int32_t Side, bool Anew, bool Begins, float Seconds)
{
    ActionStateController& Controller = m_Actor.GetController();
    const bool WasDashing = Controller.m_Mode == MoveMode::Dash;
    DashPart Next = DashPart::None;

    if (HasBody())
    {
        if (!WasDashing)
        {
            m_DashPart = DashPart::None;
        }

        if (!Anew && !WasDashing)
        {
            Next = Begins ? DashPart::Begins : DashPart::GoesOn;
        }
        else if (Begins || Controller.m_Side != Side)
        {
            Next = DashPart::Begins;
        }
        else if (Anew || !IsPlaying())
        {
            Next = DashPart::GoesOn;
        }

        // Its time runs once it goes on, and then it becomes a fast one.
        if (Next == DashPart::GoesOn || (Next == DashPart::None && m_DashPart == DashPart::GoesOn))
        {
            const bool WasFast = m_Actor.IsFastDash();
            Controller.m_DashTime += Seconds;
            Next = WasFast != m_Actor.IsFastDash() ? DashPart::GoesOn : Next;
        }

        if (Next != DashPart::None)
        {
            Play(m_Actor.GetDashAction(Side, Next == DashPart::Begins));
            Controller.m_bIsBeginning = Next == DashPart::Begins;
            m_DashPart = Next;
        }
    }
    else
    {
        Controller.m_bIsBeginning = false;
    }

    Controller.m_bDashes = true;
    Controller.m_bHasJumpedTwice = false;
    Controller.m_bFallsDeep = false;
    Controller.m_bLandsGoingOn = false;
    SetMode(MoveMode::Dash);
    Controller.m_Side = Side;
}

void StateActionGlobal::StartMove(int32_t Side, bool Begins, float Seconds)
{
    const ActionStateController& Controller = m_Actor.GetController();
    const bool FromStanding = Controller.m_Mode == MoveMode::Stand;
    MoveMode Next = Controller.m_Mode;

    switch (Controller.m_Setting)
    {
    case MoveSetting::Walk:
        Next = MoveMode::Walk;
        break;

    case MoveSetting::Run:
        Next = MoveMode::Run;
        break;

    case MoveSetting::Dash:
        Next = MoveMode::Dash;
        break;

    default:
        Next = Controller.m_bDashes ? MoveMode::Dash : Next == MoveMode::Dash ? MoveMode::Run : Next;
        break;
    }

    if (Next == MoveMode::Dash && !m_Actor.CanDash())
    {
        Next = MoveMode::Run;
    }

    if (Next == MoveMode::Run && !m_Actor.CanRun())
    {
        Next = MoveMode::Walk;
    }

    if (Next == MoveMode::Dash)
    {
        StartDash(Side, true, Begins, Seconds);
    }
    else if (Next == MoveMode::Run)
    {
        StartRun(Side, true, Begins || FromStanding);
    }
    else if (Next == MoveMode::Walk)
    {
        StartWalk(Side, true, Begins || FromStanding);
    }
}

void StateActionGlobal::BeginAgain(float Seconds)
{
    static constexpr float kStep = 0.4f;

    const ActionStateController& Controller = m_Actor.GetController();
    const bool ByAsking = Controller.m_GoOn == GoOn::Anew || Controller.m_bIsBeginning;
    const bool MayMove = m_Actor.CanMove() && (Controller.m_Mode != MoveMode::Run || m_Actor.CanRun());
    const bool WantsDash = Controller.m_Mode == MoveMode::Stand && Controller.m_bDashes && m_Actor.GetMoveKind(false) != MoveKind::None;

    switch (WantsDash ? MoveMode::Dash : Controller.m_Mode)
    {
    case MoveMode::Walk:
    case MoveMode::Run:
        if (MayMove)
        {
            StartMove(Controller.m_Side, Controller.m_GoOn != GoOn::InTheMiddle && (ByAsking || m_LastBodyUse == BodyUse::State), Seconds);
        }
        else
        {
            StartBrake(true);
        }

        break;

    case MoveMode::Dash:
        if (m_Actor.GetAirTime() > 0.0f && (m_Actor.GetFallDepth() > kStep || m_Actor.GetRiseSpeed() <= 0.0f))
        {
            StartFall(true);
        }
        else if (m_Actor.CanMove())
        {
            StartMove(Controller.m_Side, Controller.m_GoOn != GoOn::InTheMiddle && ByAsking, Seconds);
        }
        else
        {
            StartBrake(true);
        }

        break;

    case MoveMode::Brake:
        StartBrake(true);
        break;

    case MoveMode::Jump:
        StartJump(Controller.m_bJumpBegins, true);
        break;

    case MoveMode::SecondJump:
        StartSecondJump(false);
        break;

    case MoveMode::Fall:
        StartFall(true);
        break;

    case MoveMode::Land:
        StartLand(true);
        break;

    default:
        StartStand(true);
        break;
    }
}

void StateActionGlobal::StartBrake(bool Anew)
{
    ActionStateController& Controller = m_Actor.GetController();

    if (Anew || Controller.m_Mode != MoveMode::Brake)
    {
        Controller.m_bMoveMayBegin = false;
        Controller.m_MayBeCut &= ~ToBit(MoveMode::Brake);
        Play(m_Actor.GetBrakeAction(Controller.m_Side));
    }

    Controller.StopDash();
    Controller.m_bHasJumpedTwice = false;
    Controller.m_bFallsDeep = false;
    Controller.m_bLandsGoingOn = false;
    Controller.m_bIsBeginning = false;
    SetMode(MoveMode::Brake);
}

void StateActionGlobal::StartJump(bool Begins, bool Anew)
{
    ActionStateController& Controller = m_Actor.GetController();
    const bool IsFirst = !Anew && Controller.m_Mode != MoveMode::Jump;

    if (HasBody() && (Anew || Controller.m_Mode != MoveMode::Jump))
    {
        const MoveKind From = GetGroundKind();
        Play(m_Actor.GetJumpAction(From, Begins));
        Controller.m_JumpedFrom = From;
    }

    if (IsFirst)
    {
        const RunnerSpec& Spec = m_Actor.GetRunnerSpec();
        const AirStage& FromDash = m_Actor.IsFastDash() ? Spec.m_FastDashJump : Spec.m_DashJump;
        Controller.m_JumpSpeed = (m_Actor.IsDashing() ? FromDash : m_Actor.GetJumpStage()).m_JumpSpeed;
    }

    Controller.m_bJumpBegins = Begins;
    Controller.m_bHasJumpedTwice = false;
    Controller.m_bFallsDeep = false;
    Controller.m_bLandsGoingOn = false;
    Controller.m_bIsBeginning = false;
    SetMode(MoveMode::Jump);
}

void StateActionGlobal::StartSecondJump(bool Jumps)
{
    ActionStateController& Controller = m_Actor.GetController();

    if (HasBody())
    {
        const MoveKind From = GetGroundKind();
        Play(m_Actor.GetSecondJumpAction(From));
        Controller.m_JumpedFrom = From;
    }

    if (Jumps)
    {
        const RunnerSpec& Spec = m_Actor.GetRunnerSpec();
        const AirStage& FromDash = m_Actor.IsFastDash() ? Spec.m_SecondFastDashJump : Spec.m_SecondDashJump;
        Controller.m_JumpSpeed = (m_Actor.IsDashing() ? FromDash : Spec.m_SecondJump).m_JumpSpeed;
        Controller.m_bJumpBegins = true;
    }

    Controller.m_bHasJumpedTwice = true;
    Controller.m_bFallsDeep = false;
    Controller.m_bLandsGoingOn = false;
    Controller.m_bIsBeginning = false;
    SetMode(MoveMode::SecondJump);
}

void StateActionGlobal::StartFall(bool Anew)
{
    ActionStateController& Controller = m_Actor.GetController();
    const bool FallsDeep = m_Actor.LandsHard() && m_Actor.GetFallDepth() >= m_Actor.GetRunnerSpec().m_HighFall;
    const bool HasChanged = FallsDeep != Controller.m_bFallsDeep;
    Controller.m_bFallsDeep = FallsDeep;

    if (HasBody() && (Anew || HasChanged || Controller.m_Mode != MoveMode::Fall))
    {
        const bool IsKnown = Controller.m_JumpedFrom != MoveKind::Unknown && !Controller.m_bDashes;
        const MoveKind From = IsKnown ? Controller.m_JumpedFrom : GetGroundKind();
        Play(m_Actor.GetFallAction(From));
        Controller.m_JumpedFrom = From;
    }

    Controller.m_bLandsGoingOn = false;
    Controller.m_bIsBeginning = false;
    SetMode(MoveMode::Fall);
}

void StateActionGlobal::StartLand(bool Anew)
{
    ActionStateController& Controller = m_Actor.GetController();
    bool GoesOn = Controller.m_Mode == MoveMode::Land && Controller.m_bLandsGoingOn;

    if (HasBody() && (Anew || Controller.m_Mode != MoveMode::Land))
    {
        Controller.m_bMoveMayBegin = false;
        Controller.m_MayBeCut &= ~ToBit(MoveMode::Land);

        // Whoever comes down from high up stands still, whatever the stick says.
        if (!Controller.m_bFallsDeep)
        {
            const MoveKind Asked = m_Actor.GetMoveKind(false);

            if (Controller.m_bDashes)
            {
                Controller.m_JumpedFrom = MoveKind::Dash;
                GoesOn = GoesOn || m_Actor.IsStickOutForDash();
            }
            else if (Controller.m_JumpedFrom == MoveKind::Unknown)
            {
                Controller.m_JumpedFrom = Asked;
                GoesOn = GoesOn && Asked != MoveKind::None;
            }
            else if (Asked != MoveKind::None)
            {
                Controller.m_JumpedFrom = Asked;
                GoesOn = true;
            }
        }

        // The name asks whether the fall was a deep one, so that is forgotten afterwards.
        Play(m_Actor.GetLandAction(Controller.m_JumpedFrom, ActionStateController::kFront, GoesOn));
    }

    if (!GoesOn)
    {
        Controller.StopDash();
    }

    Controller.m_bLandsGoingOn = GoesOn;
    Controller.m_bHasJumpedTwice = false;
    Controller.m_bFallsDeep = false;
    Controller.m_bIsBeginning = false;
    SetMode(MoveMode::Land);
}

bool StateActionGlobal::UpdateJump(void)
{
    static constexpr int32_t kJumps = 219; // to the scripts, for the second jump in the air, too

    ActionStateController& Controller = m_Actor.GetController();
    bool HasBegun = false;

    const auto LeaveGround = [&](void)
    {
        if (Controller.m_JumpSpeed > 0.0f)
        {
            m_Actor.SetRiseSpeed(m_Actor.GetRate(Rate::JumpSpeed) * Controller.m_JumpSpeed);
        }
    };

    if (Controller.m_Mode == MoveMode::Jump)
    {
        if (Controller.m_bJumpBegins && !IsPlaying())
        {
            if (!Controller.m_bMayNotJump)
            {
                LeaveGround();
                StartJump(false, true);
            }

            Controller.m_bJumpBegins = false;
            HasBegun = true;
        }
    }
    else if (Controller.m_Mode == MoveMode::SecondJump)
    {
        if (Controller.m_bJumpBegins)
        {
            LeaveGround();
            Controller.m_bJumpBegins = false;
            HasBegun = true;
        }
    }
    else if (Controller.m_Mode != MoveMode::Fall)
    {
        Controller.m_JumpCount = 0;

        if (Controller.m_Mode != MoveMode::Land)
        {
            Controller.m_JumpedFrom = MoveKind::Unknown;
        }
    }

    bool HasJumped = false;

    if (m_Actor.CanJump())
    {
        if (m_Actor.IsJumpPressed())
        {
            StartJump(true, false);
            HasJumped = true;
        }
    }
    else if (m_Actor.CanJumpAgain() && (m_Actor.IsJumpPressed() || m_bKeepsJump))
    {
        StartSecondJump(true);
        HasJumped = true;
    }

    if (HasJumped)
    {
        ++Controller.m_JumpCount;
        m_Actor.TellScripts(kJumps);
        HasBegun = true;
    }

    Controller.m_bHasJustJumped = HasJumped;
    m_bKeepsJump = !HasJumped && m_Actor.CanKeepJump() && (m_bKeepsJump || m_Actor.IsJumpPressed());

    return HasBegun;
}

/** @brief The stick is let go. */
void StateActionGlobal::StopMoving(bool MayBrake, float KindTime)
{
    ActionStateController& Controller = m_Actor.GetController();
    const bool HasStopped = KindTime >= m_Actor.GetRunnerSpec().m_StopTime;

    switch (Controller.m_Mode)
    {
    case MoveMode::Stand:
        StartStand(false);
        break;

    case MoveMode::Walk:
    case MoveMode::Run:
    case MoveMode::Dash:
        if (HasStopped || (Controller.m_bIsBeginning && Controller.m_Mode != MoveMode::Dash))
        {
            m_Actor.LowerFlag(Flags::Flag_MoveMayBegin);
            StartBrake(false);
        }

        break;

    case MoveMode::Brake:
    case MoveMode::Land:
        if (Controller.m_Mode == MoveMode::Land && MayBrake && Controller.m_bLandsGoingOn)
        {
            if (HasStopped)
            {
                StartBrake(false);
            }
        }
        else if ((Controller.m_MayBeCut & ToBit(Controller.m_Mode)) != 0 || !IsPlaying())
        {
            if (Controller.m_Mode == MoveMode::Land && Controller.m_bLandsGoingOn)
            {
                StartBrake(false);
            }
            else
            {
                m_Actor.LowerFlag(Flags::Flag_MoveMayBegin);
                StartStand(false);
            }
        }

        break;

    default:
        break;
    }
}

bool StateActionGlobal::MayLeave(MoveMode Mode, bool MayGoOn)
{
    ActionStateController& Controller = m_Actor.GetController();

    if (Mode != MoveMode::Brake && Mode != MoveMode::Land)
    {
        return Mode <= MoveMode::Dash;
    }

    if (MayGoOn && Controller.m_Kind == MoveKind::Walk)
    {
        Controller.m_MayBeCut |= ToBit(MoveMode::Land);
    }

    // Whoever lands out of a dash without the stick out far enough does not dash on.
    const bool LosesDash = Mode == MoveMode::Land && Controller.m_bDashes && !Controller.m_bLandsGoingOn && !m_Actor.IsStickOutForDash();

    if (LosesDash && MayGoOn)
    {
        Controller.StopDash();
        StartBrake(false);

        return false;
    }

    const bool MayBeCut = (Controller.m_MayBeCut & ToBit(Mode)) != 0;
    Controller.m_MayBeCut &= ~ToBit(Mode);

    if (!MayBeCut && !Controller.m_bMoveMayBegin && IsPlaying())
    {
        return false;
    }

    if (LosesDash)
    {
        Controller.StopDash();
    }

    return true;
}

void StateActionGlobal::UpdateMode(float Seconds)
{
    ActionStateController& Controller = m_Actor.GetController();
    const MoveMode Mode = Controller.m_Mode;
    const MoveKind Asked = m_Actor.GetMoveKind(false);

    if (Controller.m_Kind != Asked)
    {
        Controller.m_Kind = Asked;
        Controller.m_KindTime = std::exchange(Controller.m_bNextKindIsOld, false) ? 1.0f : 0.0f;
    }

    if ((Mode == MoveMode::Brake || Mode == MoveMode::Land) && m_Actor.HasFlag(Flags::Flag_MoveMayBegin))
    {
        Controller.m_bMoveMayBegin = true;
    }

    const bool MayGoOn = Mode == MoveMode::Land && m_Actor.HasFlag(Flags::Flag_MoveMayGoOn);
    const float KindTime = Controller.m_KindTime;
    Controller.m_KindTime += Seconds;

    if (Asked == MoveKind::None)
    {
        StopMoving(MayGoOn, KindTime);

        return;
    }

    if (!MayLeave(Mode, MayGoOn))
    {
        return;
    }

    const bool ByStick = Controller.m_Setting == MoveSetting::ByStick;
    MoveKind Next = MoveKind::Walk;

    if (Controller.m_Setting == MoveSetting::Dash || (ByStick && Controller.m_bDashes))
    {
        Next = MoveKind::Dash;
    }
    else if (Controller.m_Setting == MoveSetting::Run || (ByStick && m_Actor.GetMoveKind(true) == MoveKind::Run))
    {
        Next = MoveKind::Run;
    }

    if (Next == MoveKind::Dash && !m_Actor.CanDash())
    {
        Next = MoveKind::Run;
    }

    if (Next == MoveKind::Run && !m_Actor.CanRun())
    {
        Next = MoveKind::Walk;
    }

    if (Next == MoveKind::Walk && ByStick && Mode == MoveMode::Run && KindTime < m_Actor.GetRunnerSpec().m_StopTime)
    {
        return;
    }

    m_Actor.LowerFlag(Flags::Flag_MoveMayBegin);

    if (Next == MoveKind::Dash)
    {
        StartDash(ActionStateController::kFront, false, false, Seconds);
    }
    else if (Next == MoveKind::Run)
    {
        StartRun(ActionStateController::kFront, false, Mode != MoveMode::Run && !Controller.m_bLandsGoingOn);
    }
    else
    {
        StartWalk(ActionStateController::kFront, false, Mode == MoveMode::Stand || (Mode == MoveMode::Land && !Controller.m_bLandsGoingOn));
    }
}

/** @brief Who does not hold the stick out for a dash in the air does not go on with it. In 0x1406A1EC0. */
void StateActionGlobal::UpdateDashInAir(float Seconds) noexcept
{
    static constexpr float kLetGoSeconds = 0.1f;

    ActionStateController& Controller = m_Actor.GetController();

    if (!Controller.m_bDashes || m_Actor.IsStickOutForDash())
    {
        Controller.m_DashLetGoTime = 0.0f;
    }
    else if (Controller.m_DashLetGoTime < kLetGoSeconds)
    {
        Controller.m_DashLetGoTime += Seconds;
    }
    else
    {
        Controller.StopDash();
    }
}

void StateActionGlobal::Update(float Seconds)
{
    static constexpr float kStep = 0.4f; // metres down that are no fall yet

    ActionStateController& Controller = m_Actor.GetController();

    if (HasBody() && (m_LastBodyUse == BodyUse::State || Controller.m_bBeginsAgain))
    {
        BeginAgain(Seconds);
    }

    if (!UpdateJump())
    {
        const bool Rises = Controller.m_Mode == MoveMode::Jump || Controller.m_Mode == MoveMode::SecondJump;
        const bool IsOffGround = Rises || Controller.m_Mode == MoveMode::Fall;

        if (IsOffGround)
        {
            UpdateDashInAir(Seconds);
        }

        if (m_Actor.GetAirTime() <= 0.0f)
        {
            if (IsOffGround && m_Actor.HasLanded())
            {
                StartLand(false);
            }
            else if (IsOffGround && !Controller.m_bJumpBegins)
            {
                StartStand(false);
            }
            else
            {
                UpdateMode(Seconds);
            }
        }
        else if (Rises && HasBody() ? IsPlaying() : m_Actor.GetFallDepth() <= kStep && (!Rises || m_Actor.GetRiseSpeed() > 0.0f))
        {
            UpdateMode(Seconds);
        }
        else
        {
            StartFall(false);
        }
    }

    m_LastBodyUse = Controller.m_BodyUse;
    Controller.m_bBeginsAgain = false;
    Controller.m_GoOn = GoOn::AsItWas;
    Controller.m_ModeTime += Seconds;
}

} // namespace snow
