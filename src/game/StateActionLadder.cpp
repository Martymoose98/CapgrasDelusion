#include "game/StateActionLadder.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>

#include "game/ActorPlayable.h"
#include "game/ScriptCallbacks.h"
#include "game/ScriptState.h"

namespace snow
{

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr float kFramesPerSecond = 60.0f;
static constexpr float kNearEnd = 0.1f;   // metres, 0x140D4F044
static constexpr float kFitRate = 0.25f;  // 0x140D4F060

StateActionLadder::StateActionLadder(ActorPlayable& Player, const Ladder& Where) noexcept
    : StateActionBase(Player), m_Player(Player), m_Ladder(Where)
{
}

void StateActionLadder::OnStart(void)
{
    static constexpr float kAtEnd = 0.25f;

    ActionStateController& Controller = m_Player.GetController();
    const bool WasInAir = m_Player.GetAirTime() > 0.0f;
    const MoveMode Before = Controller.m_Mode;

    Controller = {};
    Controller.m_PreviousMode = Before;
    Controller.m_BodyUse = BodyUse::State;
    Controller.m_bMayNotJump = true;

    m_Player.StopAction();
    m_Player.StopMoving();
    m_Player.StopRise();
    m_Player.RemoveAllPushes();
    m_Player.ClearAirTime();
    m_Player.SetCollidesWithLevel(false);
    m_Player.SetSolid(false);
    m_Player.ClearMagic();
    m_Player.SetRateOfState(Rate::Stick, 0.0f);
    m_Player.SetRateOfState(Rate::TurnSpeed, 0.0f);
    m_Player.SetRateOfState(Rate::Gravity, 0.0f);

    const CVector Place = m_Player.GetPosition();
    const CVector Nearest = m_Ladder.GetNearestPlace(Place);

    if (tp::K_MATH::GetLength(m_Ladder.m_Lower - Nearest) <= kAtEnd)
    {
        Begin(Step::FitLower);
    }
    else if (tp::K_MATH::GetLength(m_Ladder.m_Upper - Nearest) <= kAtEnd)
    {
        // Out of the air only from the side on which it is climbed.
        const CVector Aside = { Place.m_X - Nearest.m_X, 0.0f, Place.m_Z - Nearest.m_Z };
        const CVector Direction = tp::K_MATH::GetLength(Aside) > 0.0f ? tp::K_MATH::GetDirection(Aside) : CVector{ 0.0f, 0.0f, 1.0f };

        Begin(WasInAir && tp::K_MATH::DotProduct(Direction, m_Ladder.m_Normal) > 0.0f ? Step::Catch : Step::FitUpper);
    }
    else
    {
        Begin(Step::Catch);
    }

    ScriptValues Arguments;
    Arguments.Add(m_Ladder.m_Number);
    ScriptCallbacks::GetInstance().Request("PlayerInLadderCallback", &Arguments);
}

void StateActionLadder::LeaveLadder(void) noexcept
{
    m_Player.SetCollidesWithLevel(true);
    m_Player.SetSolid(true);
}

void StateActionLadder::OnEnd(void)
{
    LeaveLadder();
    m_Player.SetRootWayRate(0.0f, false);
    m_Player.SetRootTurnRate(0.0f);
    m_Player.SetRateOfState(Rate::Stick, 1.0f);
    m_Player.SetRateOfState(Rate::TurnSpeed, 1.0f);
    m_Player.SetRateOfState(Rate::Gravity, 1.0f);

    ScriptValues Arguments;
    Arguments.Add(m_Ladder.m_Number);
    ScriptCallbacks::GetInstance().Request("PlayerOutLadderCallback", &Arguments);
}

void StateActionLadder::HandleFlag(uint8_t Flag)
{
    m_bMayNotJump = m_bMayNotJump || Flag == command::RaiseFlag::Flag_NoLadderJump;
}

bool StateActionLadder::IsHolding(void) const noexcept
{
    const float Frame = m_Player.GetMotionWork().GetFrame();

    switch (m_Step)
    {
    case Step::UpEnd:
        return Frame < 70.0f;

    case Step::DownEnd:
        return Frame < 36.0f;

    case Step::JumpToTop4:
    case Step::JumpToTop2:
    case Step::JumpToTop3:
    case Step::JumpToTop5:
        return Frame < 45.0f;

    case Step::SlideLand:
        return Frame < 22.0f;

    case Step::Release:
        return false;

    default:
        return true;
    }
}

void StateActionLadder::MoveTo(const CVector& Place, float Rate) noexcept
{
    CMatrix Goal = m_Player.GetMatrix();
    Goal.SetColumn(tp::K_MATH::kTranslationColumn, Place);
    m_Mover.Start(m_Player.GetMatrix(), Goal, Rate);
}

void StateActionLadder::FitTo(bool IsUpper) noexcept
{
    static constexpr uint8_t kBoy = 0;
    static constexpr uint8_t kKaine = 4;
    static constexpr CVector kBeforeLower = { 0.0f, 0.0f, -0.7f };
    static constexpr CVector kBehindUpper = { 0.0f, 0.0f, 0.7f };
    static constexpr CVector kBehindUpperOfMen = { 0.006511f, 0.0f, 0.712327f }; // 0x140C32408

    const uint8_t Number = m_Player.GetPlayerNumber();
    const CVector& Behind = Number == kBoy || Number == kKaine ? kBehindUpper : kBehindUpperOfMen;
    CMatrix Goal = m_Ladder.GetPlaceBefore(IsUpper ? m_Ladder.m_Upper : m_Ladder.m_Lower);
    const CVector Place = tp::K_MATH::Transform(Goal, IsUpper ? Behind : kBeforeLower);

    if (IsUpper)
    {
        Goal = Goal * tp::K_MATH::MakeRotationY(-std::numbers::pi_v<float>);
    }

    Goal.SetColumn(tp::K_MATH::kTranslationColumn, Place);
    m_Mover.Start(m_Player.GetMatrix(), Goal, kFitRate);
}

void StateActionLadder::Begin(Step New, bool ChangesHand)
{
    static constexpr float kShorterJump = 0.66667f;
    static constexpr float kFloats = 0.01f; // of gravity, over the upper end

    // How much of the height of its motion a jump over the upper end keeps, by JumpToTop.
    static constexpr float kHeights[] = { 1.0f, 0.63f, 0.815f, 1.185f }; // 0x140C3240C to 0x140C32418

    m_Step = New;
    m_NextStep = Step::None;
    m_JumpAsked = m_JumpAsked == Asked::Now ? Asked::Before : Asked::No;
    m_bWaits = New == Step::UpStay || New == Step::DownStay || New == Step::SlideBegin || New == Step::Slide;
    m_bMayNotJump = false;
    m_bReachesLowerEnd = false;

    if (ChangesHand)
    {
        m_Hand = m_Hand == Hand::Left ? Hand::Right : Hand::Left;
    }

    const auto Play = [this](const char* Name, bool HasHand)
    {
        static constexpr const char* kHands[] = { "_l", "_r", "" };

        m_Player.PlayAction((std::string(Name) + (HasHand ? kHands[static_cast<size_t>(m_Hand)] : "")).c_str());
    };

    float WayRate = 1.0f;
    float TurnRate = 1.0f;
    CVector WayScale = { 1.0f, 1.0f, 1.0f };

    switch (New)
    {
    case Step::FitLower:
    case Step::FitUpper:
        Play("ladder_fitting", false);
        FitTo(New == Step::FitUpper);
        break;

    case Step::UpBegin:
        m_Hand = Hand::Left;
        Play("ladder_up_begin", true);
        break;

    case Step::UpStay:
        Play("ladder_up_stay", true);
        break;

    case Step::Up:
        Play("ladder_up", true);
        break;

    case Step::UpEnd:
        Play("ladder_up_end", true);
        break;

    case Step::DownBegin:
        // The motion begins with the back to the ladder, whichever way the body itself looks.
        m_Player.SetYaw(std::atan2(-m_Ladder.m_Normal.m_X, -m_Ladder.m_Normal.m_Z));
        Play("ladder_down_begin_01", false);
        m_Hand = Hand::Left;
        break;

    case Step::DownStay:
        Play("ladder_down_stay", true);
        break;

    case Step::Down:
        Play("ladder_down", true);
        break;

    case Step::DownEnd:
        Play("ladder_down_end", true);
        break;

    case Step::Jump:
    case Step::JumpShorter:
        WayRate = New == Step::JumpShorter ? kShorterJump : 1.0f;
        Play("ladder_jump", true);
        break;

    case Step::JumpToTop4:
    case Step::JumpToTop2:
    case Step::JumpToTop3:
    case Step::JumpToTop5:
        WayScale.m_Y = kHeights[static_cast<int32_t>(New) - static_cast<int32_t>(Step::JumpToTop4)];
        Play("ladder_jump_land", true);
        m_Player.SetRateOfState(Rate::Gravity, kFloats);
        break;

    case Step::SlideBegin:
        Play("ladder_slide_begin", true);
        m_NextStep = Step::Slide;
        break;

    case Step::Slide:
        Play("ladder_slide_loop", false);
        break;

    case Step::SlideStop:
        Play("ladder_slide_stop", false);
        m_Hand = Hand::Left;
        WayRate = 0.0f;
        TurnRate = 0.0f;
        break;

    case Step::SlideLand:
    {
        static constexpr float kOffLadder = 0.001f;

        Play("ladder_slide_land", false);
        LeaveLadder();
        m_Player.AddWay(m_Ladder.m_Normal * kOffLadder);
        break;
    }

    case Step::Catch:
    {
        static constexpr int32_t kLowestRung = 1;
        static constexpr int32_t kRungsUnderTop = 4;

        // Not on the ground, and not where the way over the upper end begins. A ladder of a few rungs has only the second.
        const CVector Nearest = m_Ladder.GetNearestPlace(m_Player.GetPosition());
        const Ladder::Rung Rung = m_Ladder.FindRung(Nearest);
        const int32_t Index = std::min(std::max(Rung.m_Index, kLowestRung), Rung.m_Count - kRungsUnderTop);
        const CVector Hold = { Rung.m_Place.m_X, m_Ladder.m_Lower.m_Y + static_cast<float>(Index) * Rung.m_Height, Rung.m_Place.m_Z };

        m_Hand = Hand::Left;
        WayRate = 0.0f;
        TurnRate = 0.0f;
        m_Mover.Start(m_Player.GetMatrix(), m_Ladder.GetPlaceBefore(Hold), kFitRate);
        Play("ladder_catch", true);
        break;
    }

    case Step::Release:
        Play("ladder_release", false);
        WayRate = 0.0f;
        TurnRate = 0.0f;
        m_Player.SetRateOfState(Rate::Gravity, 1.0f);
        m_Player.SetCollidesWithLevel(true);
        break;

    default:
        break;
    }

    // Here it is the state that has the motion take the body along: no action of a ladder says so. +0x16231.
    m_Player.SetRootWayRate(WayRate, false);
    m_Player.SetRootWayScale(WayScale);
    m_Player.SetRootTurnRate(TurnRate);
}

void StateActionLadder::BeginJump(const Ladder::Rung& Rung)
{
    static constexpr int32_t kToTop2 = 2;
    static constexpr int32_t kToTop3 = 3;
    static constexpr int32_t kToTop4 = 4;
    static constexpr int32_t kToTop5 = 5;
    static constexpr int32_t kShorter = 6;

    const int32_t Left = Rung.m_Count - Rung.m_Index;

    Begin(Left <= kToTop2    ? Step::JumpToTop2
          : Left == kToTop3  ? Step::JumpToTop3
          : Left == kToTop4  ? Step::JumpToTop4
          : Left == kToTop5  ? Step::JumpToTop5
          : Left == kShorter ? Step::JumpShorter
                             : Step::Jump);
}

StateActionLadder::Wants StateActionLadder::ReadHands(void)
{
    const PlayerInput& Input = m_Player.GetHands();
    const float Stick = m_Player.GetRawStick().m_Y;

    Wants Hands;
    Hands.m_bUp = Stick > 0.0f;
    Hands.m_bDown = Stick < 0.0f;
    Hands.m_bLetsGo = Input.m_bUsePressed;

    // The button for evading does the same as long as the stick points up.
    const bool Evades = Hands.m_bUp && m_Player.GetWishButton(Wish::Dodge, true).m_bHeld;

    if ((Input.m_bJumpPressed || Evades) && !m_bWaits)
    {
        m_JumpAsked = Asked::Now;
    }

    Hands.m_bJumps = !m_bMayNotJump && (Input.m_bJumpHeld || Evades || m_JumpAsked == Asked::Before);
    Hands.m_bAsksForJump = !m_bMayNotJump && m_JumpAsked == Asked::Now;

    return Hands;
}

void StateActionLadder::GoToPlace(float Seconds)
{
    if (!m_Mover.Update(Seconds))
    {
        return;
    }

    if (m_Mover.IsGoing())
    {
        m_Player.AddWay(m_Mover.GetPosition() - m_Player.GetPosition());
        m_Player.SetYaw(m_Mover.GetYaw());
    }
    else
    {
        m_Player.SetMatrix(m_Mover.GetMatrix());
    }
}

void StateActionLadder::UpdateStay(const Wants& Hands, const Ladder::Rung& Rung)
{
    static constexpr int32_t kRungsUnderTop = 4;

    if (Hands.m_bJumps)
    {
        BeginJump(Rung);
    }
    else if (Hands.m_bUp)
    {
        Begin(Rung.m_Count - Rung.m_Index <= kRungsUnderTop ? Step::UpEnd : Step::Up);
    }
    else if (Hands.m_bDown)
    {
        Begin(Rung.m_Index <= 1 ? Step::DownEnd : Step::SlideBegin);
    }
}

void StateActionLadder::UpdateUpBegin(const Wants& Hands, const Ladder::Rung& Rung)
{
    static constexpr float kMayJump = 41.0f; // from this frame on
    static constexpr float kJumpFrame = 5.0f;
    static constexpr float kJumpRate = 0.18f;

    if (!m_Player.IsActionPlaying())
    {
        m_Player.SetPosition(Rung.m_Place);
        Begin(Step::UpStay);

        return;
    }

    if (m_Player.GetMotionWork().GetFrame() < kMayJump || (!Hands.m_bJumps && !Hands.m_bAsksForJump))
    {
        return;
    }

    // Out of the motion that is not at its end yet: from the rung that it is on the way to.
    const CVector Place = m_Player.GetPosition();
    const Ladder::Rung Next = m_Ladder.FindRung({ Place.m_X, Place.m_Y + Rung.m_Height * 0.5f, Place.m_Z });

    m_JumpAsked = Asked::No;
    m_Player.SetNextStart(kJumpFrame);
    BeginJump(Next);
    MoveTo(Next.m_Place, kJumpRate);
}

bool StateActionLadder::UpdateUpEnd(const Wants& Hands, const Ladder::Rung& Rung)
{
    static constexpr float kStands = 77.0f; // from this frame on
    static constexpr float kDepth = 0.26f;
    static constexpr float kAbove = 0.15f;

    if (!m_Player.IsActionPlaying())
    {
        return true;
    }

    if (m_Player.GetMotionWork().GetFrame() >= kStands)
    {
        m_Player.PutOnFloor(kDepth, false, kAbove);
    }
    else if (Hands.m_bJumps)
    {
        BeginJump(Rung);
    }

    return false;
}

void StateActionLadder::UpdateDown(float OverLowerEnd)
{
    const bool IsPlaying = m_Player.IsActionPlaying();

    if (m_bReachesLowerEnd)
    {
        if (!IsPlaying || OverLowerEnd > kNearEnd)
        {
            Begin(Step::DownEnd);
        }
    }
    else if (OverLowerEnd <= kNearEnd)
    {
        if (IsPlaying)
        {
            m_bReachesLowerEnd = true;
        }
        else
        {
            Begin(Step::DownEnd);
        }
    }
    else if (m_Player.GetRawStick().m_Y < 0.0f)
    {
        Begin(Step::SlideBegin);
    }
    else if (!IsPlaying)
    {
        Begin(Step::DownStay, true);
    }
}

void StateActionLadder::UpdateJump(const Wants& Hands, const Ladder::Rung& Rung, float Height)
{
    static constexpr int32_t kRungsUnderTop = 3;
    static constexpr float kMayJumpAgain = 60.0f;

    if (Rung.m_Count - Rung.m_Index <= kRungsUnderTop && Height >= Rung.m_Place.m_Y - kNearEnd)
    {
        m_Player.SetPosition(Rung.m_Place);
        Begin(Step::UpEnd, true);
    }
    else if (m_Player.IsAtFrame(kMayJumpAgain) && (Hands.m_bJumps || Hands.m_bAsksForJump))
    {
        m_JumpAsked = Asked::No;
        BeginJump(Rung);
    }
    else if (!m_Player.IsActionPlaying())
    {
        Begin(Step::UpStay);
    }
}

bool StateActionLadder::UpdateJumpToTop(void)
{
    static constexpr float kFalls = 47.0f; // from this frame on

    if (!m_Player.IsActionPlaying() || m_Player.HasLanded())
    {
        return true;
    }

    if (m_Player.IsAtFrame(kFalls))
    {
        ActionStateController& Controller = m_Player.GetController();

        if (Controller.m_Mode != MoveMode::Fall)
        {
            Controller.m_ModeTime = 0.0f;
            Controller.m_PreviousMode = Controller.m_Mode;
        }

        Controller.m_Mode = MoveMode::Fall;
        m_Player.SetRateOfState(Rate::Gravity, 1.0f);
        m_Player.SetCollidesWithLevel(true);
    }

    return false;
}

void StateActionLadder::UpdateSlide(const Wants& Hands, const Ladder::Rung& Rung, float Height, float Seconds)
{
    static constexpr float kAtLowerEnd = 0.05f;
    static constexpr float kSpeed = -0.15f * kFramesPerSecond; // retail goes so far in each frame, however long that is

    if (Rung.m_Index <= 1)
    {
        if (Height - m_Ladder.m_Lower.m_Y <= kAtLowerEnd)
        {
            m_Player.SetPosition(Rung.m_Place);
            Begin(Step::SlideLand);

            return;
        }
    }
    else if (const float Over = Height - Rung.m_Place.m_Y; !Hands.m_bDown && Over > 0.0f && Over <= kNearEnd)
    {
        MoveTo(Rung.m_Place, kFitRate);
        Begin(Step::SlideStop);

        return;
    }

    m_Player.AddWay({ 0.0f, kSpeed * Seconds, 0.0f });
}

/** @brief It falls off, and is over when it stands on something. */
bool StateActionLadder::UpdateRelease(void) const noexcept { return !m_Player.IsActionPlaying() || m_Player.HasLanded(); }

bool StateActionLadder::Update(float Seconds)
{
    static constexpr float kOffLadder = 0.2f;

    if (!Ladders::GetInstance().IsEnabled(m_Ladder.m_Number) || m_bIsHit)
    {
        return true;
    }

    if (m_NextStep != Step::None && !m_Player.IsActionPlaying())
    {
        Begin(m_NextStep);
    }

    const Wants Hands = ReadHands();
    const float Height = m_Player.GetPosition().m_Y;

    GoToPlace(Seconds);

    // Not while it gets on or off, or at the end of a jump.
    static constexpr Step kMayLetGo[] = { Step::UpStay, Step::Up, Step::DownStay, Step::Down, Step::Jump, Step::SlideBegin, Step::Slide };

    if (Hands.m_bLetsGo && std::ranges::find(kMayLetGo, m_Step) != std::end(kMayLetGo))
    {
        Begin(Step::Release);
    }

    const CVector Place = m_Player.GetPosition();
    const Ladder::Rung Rung = m_Ladder.FindRung(Place);
    const bool IsPlaying = m_Player.IsActionPlaying();

    switch (m_Step)
    {
    case Step::FitLower:
    case Step::FitUpper:
        if (!m_Mover.IsGoing())
        {
            Begin(m_Step == Step::FitLower ? Step::UpBegin : Step::DownBegin);
        }

        return false;

    case Step::UpBegin:
        UpdateUpBegin(Hands, Rung);

        return false;

    case Step::UpStay:
    case Step::DownStay:
        UpdateStay(Hands, Rung);

        return false;

    case Step::Up:
        if (m_Ladder.m_Upper.m_Y - Height <= kNearEnd)
        {
            Begin(Step::UpEnd);
        }
        else if (!IsPlaying)
        {
            Begin(Step::UpStay, true);
        }

        return false;

    case Step::UpEnd:
        return UpdateUpEnd(Hands, Rung);

    case Step::DownBegin:
        if (!IsPlaying)
        {
            m_Player.SetPosition(Rung.m_Place);
            Begin(Step::DownStay, true);
        }

        return false;

    case Step::Down:
        UpdateDown(Height - m_Ladder.m_Lower.m_Y);

        return false;

    case Step::DownEnd:
    case Step::SlideLand:
        if (!IsPlaying)
        {
            return true;
        }

        if (m_Ladder.GetDistance(Place) > kOffLadder)
        {
            LeaveLadder();
        }

        return false;

    case Step::Jump:
    case Step::JumpShorter:
        UpdateJump(Hands, Rung, Height);

        return false;

    case Step::JumpToTop4:
    case Step::JumpToTop2:
    case Step::JumpToTop3:
    case Step::JumpToTop5:
        return UpdateJumpToTop();

    case Step::Slide:
        UpdateSlide(Hands, Rung, Height, Seconds);

        return false;

    case Step::SlideStop:
    case Step::Catch:
        if (!IsPlaying && !m_Mover.IsGoing())
        {
            m_Player.SetPosition(m_Step == Step::SlideStop ? Rung.m_Place : Place);
            Begin(m_Step == Step::SlideStop ? Step::DownStay : Step::UpStay);
        }

        return false;

    case Step::Release:
        return UpdateRelease();

    default:
        return false;
    }
}

} // namespace snow
