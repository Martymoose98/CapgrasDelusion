#include "game/StateActionMove.h"

#include "capgras/Log.h"
#include "game/ActorActionBody.h"

namespace snow
{

using Flags = command::RaiseFlag;

static constexpr uint16_t ToBit(MoveMode Mode) noexcept { return static_cast<uint16_t>(1u << static_cast<int32_t>(Mode)); }

void StateActionMove::Start(void)
{
    m_bHasBegun = false;
    m_Actor.GetController().m_Side = ActionStateController::kFront;
}

void StateActionMove::SetMode(MoveMode Mode) noexcept
{
    ActionStateController& Controller = m_Actor.GetController();

    if (Controller.m_Mode != Mode)
    {
        Controller.m_ModeTime = 0.0f;
        Controller.m_PreviousMode = Controller.m_Mode;
    }

    Controller.m_Mode = Mode;
}

void StateActionMove::Play(const std::string& Name)
{
    if (!Name.empty() && !m_Actor.PlayAction(Name.c_str()))
    {
        capgras::Log("the player has no action %s", Name.c_str());
    }
}

void StateActionMove::StartStand(bool Anew)
{
    ActionStateController& Controller = m_Actor.GetController();
    const std::string Name = m_Actor.GetStandAction();

    if (Anew || Controller.m_Mode != MoveMode::Stand || (!m_Actor.IsActionPlaying(Name.c_str()) && !m_Actor.IsActionPlaying()))
    {
        Play(Name);
    }

    Controller.m_bHasJumpedTwice = false;
    Controller.m_bFallsDeep = false;
    Controller.m_bLandsGoingOn = false;
    Controller.m_bIsBeginning = false;
    SetMode(MoveMode::Stand);
}

void StateActionMove::StartWalk(int32_t Side, bool Begins)
{
    ActionStateController& Controller = m_Actor.GetController();
    const bool WasMoving = Controller.m_Mode == MoveMode::Walk || Controller.m_Mode == MoveMode::Run;
    const bool GoesOn =
        WasMoving && !Begins && m_Actor.IsActionPlaying() && Controller.m_Mode == MoveMode::Walk && Controller.m_Side == Side;

    if (!GoesOn)
    {
        Play(m_Actor.GetWalkAction(Side, Begins));
        Controller.m_bIsBeginning = Begins;
    }

    Controller.m_bHasJumpedTwice = false;
    Controller.m_bFallsDeep = false;
    Controller.m_bLandsGoingOn = false;
    SetMode(MoveMode::Walk);
    Controller.m_Side = Side;
}

void StateActionMove::StartRun(int32_t Side, bool Begins)
{
    ActionStateController& Controller = m_Actor.GetController();
    const bool GoesOn = Controller.m_Mode == MoveMode::Run && !Begins && m_Actor.IsActionPlaying() && Controller.m_Side == Side;

    if (!GoesOn)
    {
        Play(m_Actor.GetRunAction(Side, Begins));
        Controller.m_bIsBeginning = Begins;
    }

    Controller.m_bHasJumpedTwice = false;
    Controller.m_bFallsDeep = false;
    Controller.m_bLandsGoingOn = false;
    SetMode(MoveMode::Run);
    Controller.m_Side = Side;
}

void StateActionMove::StartBrake(bool Anew)
{
    ActionStateController& Controller = m_Actor.GetController();

    if (Anew || Controller.m_Mode != MoveMode::Brake)
    {
        Controller.m_bMoveMayBegin = false;
        Controller.m_MayBeCut &= ~ToBit(MoveMode::Brake);
        Play(m_Actor.GetBrakeAction(Controller.m_Side));
    }

    Controller.m_bHasJumpedTwice = false;
    Controller.m_bFallsDeep = false;
    Controller.m_bLandsGoingOn = false;
    Controller.m_bIsBeginning = false;
    SetMode(MoveMode::Brake);
}

void StateActionMove::StartJump(bool Begins, bool Anew)
{
    ActionStateController& Controller = m_Actor.GetController();
    const bool IsFirst = !Anew && Controller.m_Mode != MoveMode::Jump;

    if (Anew || Controller.m_Mode != MoveMode::Jump)
    {
        const MoveKind From = m_Actor.GetMoveKind(false);
        Play(m_Actor.GetJumpAction(From, Begins));
        Controller.m_JumpedFrom = From;
    }

    if (IsFirst)
    {
        Controller.m_JumpSpeed = m_Actor.GetRunnerSpec().m_Jump.m_JumpSpeed;
    }

    Controller.m_bJumpBegins = Begins;
    Controller.m_bHasJumpedTwice = false;
    Controller.m_bFallsDeep = false;
    Controller.m_bLandsGoingOn = false;
    Controller.m_bIsBeginning = false;
    SetMode(MoveMode::Jump);
}

void StateActionMove::StartSecondJump(void)
{
    ActionStateController& Controller = m_Actor.GetController();
    const MoveKind From = m_Actor.GetMoveKind(false);
    Play(m_Actor.GetSecondJumpAction(From));
    Controller.m_JumpedFrom = From;
    Controller.m_JumpSpeed = m_Actor.GetRunnerSpec().m_SecondJump.m_JumpSpeed;
    Controller.m_bJumpBegins = true;
    Controller.m_bHasJumpedTwice = true;
    Controller.m_bFallsDeep = false;
    Controller.m_bLandsGoingOn = false;
    Controller.m_bIsBeginning = false;
    SetMode(MoveMode::SecondJump);
}

void StateActionMove::StartFall(bool Anew)
{
    ActionStateController& Controller = m_Actor.GetController();
    const bool FallsDeep = m_Actor.GetFallDepth() >= m_Actor.GetRunnerSpec().m_HighFall;
    const bool HasChanged = FallsDeep != Controller.m_bFallsDeep;
    Controller.m_bFallsDeep = FallsDeep;

    if (Anew || HasChanged || Controller.m_Mode != MoveMode::Fall)
    {
        const MoveKind From = Controller.m_JumpedFrom != MoveKind::Unknown ? Controller.m_JumpedFrom : m_Actor.GetMoveKind(false);
        Play(m_Actor.GetFallAction(From));
        Controller.m_JumpedFrom = From;
    }

    Controller.m_bLandsGoingOn = false;
    Controller.m_bIsBeginning = false;
    SetMode(MoveMode::Fall);
}

void StateActionMove::StartLand(bool Anew)
{
    ActionStateController& Controller = m_Actor.GetController();
    bool GoesOn = Controller.m_Mode == MoveMode::Land && Controller.m_bLandsGoingOn;

    if (Anew || Controller.m_Mode != MoveMode::Land)
    {
        Controller.m_bMoveMayBegin = false;
        Controller.m_MayBeCut &= ~ToBit(MoveMode::Land);

        // Whoever comes down from high up stands still, whatever the stick says.
        if (!Controller.m_bFallsDeep)
        {
            const MoveKind Asked = m_Actor.GetMoveKind(false);

            if (Controller.m_JumpedFrom == MoveKind::Unknown)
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

    Controller.m_bLandsGoingOn = GoesOn;
    Controller.m_bHasJumpedTwice = false;
    Controller.m_bFallsDeep = false;
    Controller.m_bIsBeginning = false;
    SetMode(MoveMode::Land);
}

bool StateActionMove::UpdateJump(void)
{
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
        if (Controller.m_bJumpBegins && !m_Actor.IsActionPlaying())
        {
            LeaveGround();
            StartJump(false, true);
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
        StartSecondJump();
        HasJumped = true;
    }

    if (HasJumped)
    {
        ++Controller.m_JumpCount;
        HasBegun = true;
    }

    m_bKeepsJump = !HasJumped && m_Actor.CanKeepJump() && (m_bKeepsJump || m_Actor.IsJumpPressed());

    return HasBegun;
}

/** @brief The stick is let go. */
void StateActionMove::StopMoving(bool MayBrake)
{
    ActionStateController& Controller = m_Actor.GetController();
    const bool HasStopped = Controller.m_KindTime >= m_Actor.GetRunnerSpec().m_StopTime;

    switch (Controller.m_Mode)
    {
    case MoveMode::Stand:
        StartStand(false);
        break;

    case MoveMode::Walk:
    case MoveMode::Run:
        if (Controller.m_bIsBeginning || HasStopped)
        {
            m_Actor.SetFlag(Flags::Flag_MoveMayBegin, false);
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
        else if ((Controller.m_MayBeCut & ToBit(Controller.m_Mode)) != 0 || !m_Actor.IsActionPlaying())
        {
            if (Controller.m_Mode == MoveMode::Land && Controller.m_bLandsGoingOn)
            {
                StartBrake(false);
            }
            else
            {
                m_Actor.SetFlag(Flags::Flag_MoveMayBegin, false);
                StartStand(false);
            }
        }

        break;

    default:
        break;
    }
}

void StateActionMove::UpdateMode(float Seconds)
{
    ActionStateController& Controller = m_Actor.GetController();
    const MoveMode Mode = Controller.m_Mode;
    const MoveKind Asked = m_Actor.GetMoveKind(false);

    if (Controller.m_Kind != Asked)
    {
        Controller.m_Kind = Asked;
        Controller.m_KindTime = 0.0f;
    }

    if ((Mode == MoveMode::Brake || Mode == MoveMode::Land) && m_Actor.HasFlag(Flags::Flag_MoveMayBegin))
    {
        Controller.m_bMoveMayBegin = true;
    }

    const bool MayGoOn = Mode == MoveMode::Land && m_Actor.HasFlag(Flags::Flag_MoveMayGoOn);
    const float KindTime = Controller.m_KindTime;

    if (Asked == MoveKind::None)
    {
        StopMoving(MayGoOn);
        Controller.m_KindTime += Seconds;
        return;
    }

    bool MayMove = Mode <= MoveMode::Dash;

    if (Mode == MoveMode::Brake || Mode == MoveMode::Land)
    {
        if (MayGoOn && Asked == MoveKind::Walk)
        {
            Controller.m_MayBeCut |= ToBit(MoveMode::Land);
        }

        const bool MayBeCut = (Controller.m_MayBeCut & ToBit(Mode)) != 0;
        Controller.m_MayBeCut &= ~ToBit(Mode);
        MayMove = MayBeCut || Controller.m_bMoveMayBegin || !m_Actor.IsActionPlaying();
    }

    if (MayMove)
    {
        const bool Runs = Controller.m_Setting == MoveSetting::ByStick ? m_Actor.GetMoveKind(true) == MoveKind::Run
                                                                       : Controller.m_Setting == MoveSetting::Run && m_Actor.CanRun();

        if (Runs)
        {
            m_Actor.SetFlag(Flags::Flag_MoveMayBegin, false);
            StartRun(ActionStateController::kFront, Mode != MoveMode::Run && !Controller.m_bLandsGoingOn);
        }
        else if (Controller.m_Setting != MoveSetting::ByStick || Mode != MoveMode::Run || KindTime >= m_Actor.GetRunnerSpec().m_StopTime)
        {
            m_Actor.SetFlag(Flags::Flag_MoveMayBegin, false);
            StartWalk(ActionStateController::kFront, Mode == MoveMode::Stand || (Mode == MoveMode::Land && !Controller.m_bLandsGoingOn));
        }
    }

    Controller.m_KindTime += Seconds;
}

void StateActionMove::Update(float Seconds)
{
    static constexpr float kStep = 0.4f; // metres down that are no fall yet

    ActionStateController& Controller = m_Actor.GetController();
    capgras::NotBuilt(0x1406A34C0, "turning round on the spot while running");

    if (!m_bHasBegun)
    {
        StartStand(true);
        m_bHasBegun = true;
    }

    if (!UpdateJump())
    {
        const bool Rises = Controller.m_Mode == MoveMode::Jump || Controller.m_Mode == MoveMode::SecondJump;

        if (m_Actor.GetAirTime() <= 0.0f)
        {
            if ((Rises || Controller.m_Mode == MoveMode::Fall) && m_Actor.HasLanded())
            {
                StartLand(false);
            }
            else if ((Rises || Controller.m_Mode == MoveMode::Fall) && !Controller.m_bJumpBegins)
            {
                StartStand(false);
            }
            else
            {
                UpdateMode(Seconds);
            }
        }
        else if (Rises ? m_Actor.IsActionPlaying() : m_Actor.GetFallDepth() <= kStep)
        {
            UpdateMode(Seconds);
        }
        else
        {
            StartFall(false);
        }
    }

    Controller.m_ModeTime += Seconds;
}

} // namespace snow
