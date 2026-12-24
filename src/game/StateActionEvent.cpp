#include "game/StateActionEvent.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "game/ActorPlayable.h"
#include "game/CollisionWorld.h"
#include "game/StateActionTalk.h"

namespace snow
{

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr float kPi = std::numbers::pi_v<float>;
static constexpr float kRadiansPerDegree = kPi / 180.0f;

static CVector OverGround(const CVector& Way) noexcept { return { Way.m_X, 0.0f, Way.m_Z }; }

StateActionEvent::StateActionEvent(ActorPlayable& Player) noexcept : StateActionBase(Player), m_Player(Player) {}

void StateActionEvent::OnStart(void)
{
    m_Player.StandStill();
    m_Player.GetController().m_bMayNotJump = true;
    m_Player.GetController().m_BodyUse = BodyUse::State;
    Begin();
}

void StateActionEvent::OnEnd(void)
{
    static constexpr float kPassingSeconds = 0.13333334f; // 0x3E088889, so that it can step away from who is too near (inferred)

    m_Player.SetPassingSeconds(kPassingSeconds);
    m_Player.SetRootWayRate(0.0f, false);
    m_Player.SetRootTurnRate(0.0f);
    m_Player.SetGroundDirection(SpeedDirection::ByFacing);
}

void StateActionEvent::LetFeetGoOn(void) noexcept
{
    ActionStateController& Controller = m_Player.GetController();
    Controller.m_BodyUse = BodyUse::Mode;
    Controller.m_bBeginsAgain = true;
}

void StateActionEvent::Begin(void)
{
    m_Player.SetRootWayRate(0.0f, false);
    m_Player.SetRootTurnRate(0.0f);
    m_Player.SetGroundDirection(SpeedDirection::ByFacing);
    m_Player.SetLastingSpeedRate(1.0f);
    m_Seconds = 0.0f;
    m_bPlaysAction = false;

    switch (m_Player.GetScriptAction().m_Kind)
    {
    case ScriptAction::Kind::Stand:
        LetFeetGoOn();
        break;

    case ScriptAction::Kind::Look:
        BeginLook();
        break;

    case ScriptAction::Kind::Seek:
        BeginSeek();
        break;

    case ScriptAction::Kind::PlayMotion:
        BeginMotion();
        break;

    default:
        break;
    }
}

bool StateActionEvent::TryToTalk(void)
{
    const ScriptAction& Action = m_Player.GetScriptAction();

    if (Action.m_Talk == ScriptAction::Talk::None)
    {
        return false;
    }

    auto Talk = std::make_unique<StateActionTalk>(m_Player, Action.m_TalkPartner);

    if (CActor::Find(Action.m_TalkPartner) != nullptr)
    {
        Action.m_Talk == ScriptAction::Talk::Speaks ? Talk->Speak(false) : Talk->Listen(false);
    }

    m_Player.DoForScript({});
    m_Player.RequestState(std::move(Talk));

    return true;
}

void StateActionEvent::BeginMotion(void)
{
    const ScriptAction& Action = m_Player.GetScriptAction();
    const bool Loops = Action.m_Count != 1 && Action.m_Count != -1;
    std::string Name = Action.m_Motion;
    std::replace(Name.begin(), Name.end(), '^', '-');
    m_Player.GetController().m_BodyUse = BodyUse::State;

    if (m_Player.PlayAction(Name.c_str()))
    {
        m_bPlaysAction = true;
        return;
    }

    m_Player.StopAction();

    if (m_Player.GetMotionWork().Play(Action.m_Motion.c_str(), Action.m_BlendFrames, 1.0f, Action.m_StartFrame))
    {
        m_Player.GetFace().OnBodyMotion();
        m_Player.GetMotionWork().SetLoop(Loops);
        m_Player.SetRootWayRate(1.0f, false);
        m_Player.SetRootTurnRate(1.0f);
    }
}

void StateActionEvent::UpdateMotion(void)
{
    ScriptAction& Action = m_Player.GetScriptAction();

    if (m_bPlaysAction)
    {
        if (!m_Player.IsActionPlaying())
        {
            if (Action.m_Count >= 0)
            {
                LetFeetGoOn();
            }

            m_bPlaysAction = false;
            Action.m_Count = 0;
            m_Player.FinishScriptAction();
        }

        return;
    }

    if (Action.m_Count == 0 || !m_Player.GetMotionWork().HasEnded())
    {
        return;
    }

    const bool KeepsLastPose = Action.m_Count < 0;
    Action.m_Count += KeepsLastPose ? 1 : -1;

    if (Action.m_Count == 0)
    {
        if (!KeepsLastPose)
        {
            LetFeetGoOn();
        }

        m_Player.FinishScriptAction();
    }
    else if (Action.m_Count == -1)
    {
        m_Player.GetMotionWork().SetLoop(false);
    }
}

float StateActionEvent::GetWayLeft(void) const noexcept
{
    return tp::K_MATH::GetLength(OverGround(m_Player.GetScriptAction().m_Goal - m_Player.GetPosition()));
}

void StateActionEvent::BeginSeek(void)
{
    const ScriptAction& Action = m_Player.GetScriptAction();
    LetFeetGoOn();
    m_Way = Action.m_Ignored >= 0.0f && GetWayLeft() <= Action.m_Ignored ? Way::There : Way::Going;

    if (m_Way == Way::There)
    {
        // Retail tells the script in the next frame, too.
        return;
    }

    m_Player.SetGroundDirection(SpeedDirection::ByStick);
    m_Player.SetRootWayRate(m_Player.GetRootWayRate(), true);
    m_Player.SetLastingSpeedRate(Action.m_SpeedRate);
}

void StateActionEvent::HoldStick(void)
{
    if (m_Player.GetScriptAction().m_Kind != ScriptAction::Kind::Seek)
    {
        return;
    }

    if (m_Way == Way::Going)
    {
        const CVector Left = OverGround(m_Player.GetScriptAction().m_Goal - m_Player.GetPosition());
        m_Player.ForceStick(tp::K_MATH::GetLength(Left) > 0.0f ? tp::K_MATH::GetDirection(Left) : CVector{ 0.0f, 0.0f, 1.0f });
    }
    else if (m_Way == Way::Stopping)
    {
        m_Player.ForceStick({});
    }
}

void StateActionEvent::UpdateSeek(void)
{
    static constexpr float kNear = 0.1f;          // 0x140D4F044
    static constexpr float kStandsStill = 0.001f; // metres in a frame, 0x140ABDC10
    static constexpr float kPatience = 20.0f;     // seconds, 0x140AC06B4: whatever is in the way, the scene goes on
    static constexpr float kSlideSeconds = 0.1f;

    const ScriptAction& Action = m_Player.GetScriptAction();

    if (!Action.m_bRuns)
    {
        m_Player.Forbid(Forbidden_Run | Forbidden_Dash);
    }

    if (m_Way == Way::There)
    {
        m_Player.SetLastingSpeedRate(1.0f);
        m_Player.FinishScriptAction();
        return;
    }

    if (m_Way == Way::Sliding)
    {
        const float Part = std::min((m_Seconds - m_From) / kSlideSeconds, 1.0f);
        const CVector Next = m_Start + OverGround(Action.m_Goal - m_Start) * Part;
        m_Player.AddWay(OverGround(Next - m_Player.GetPosition()));

        if (Part >= 1.0f)
        {
            EndSeek(false);
        }

        return;
    }

    const float Speed = tp::K_MATH::GetLength(m_Player.GetSpeedVector());

    if (m_Way == Way::Stopping)
    {
        if (Speed <= 0.0f && tp::K_MATH::GetLength(m_Player.GetLastWay()) <= kStandsStill)
        {
            EndSeek(true);
        }

        return;
    }

    if (Speed <= 0.0f && m_Player.GetRootWayRate() == 0.0f)
    {
        return;
    }

    const float Left = GetWayLeft();

    if (Left < kNear && Action.m_Arrival == ScriptAction::Arrival::OnTheSpot)
    {
        m_Way = Way::Sliding;
        m_From = m_Seconds;
        m_Start = m_Player.GetPosition();
        m_Player.SetLastingSpeedRate(1.0f);
        m_Player.StopMoving();
    }
    else if (Left < kNear)
    {
        EndSeek(true);
    }
    else if (Action.m_bRuns && Speed * Speed >= Left * 2.0f * m_Player.GetBraking())
    {
        m_Way = Way::Stopping;
    }
    else if (m_Seconds > kPatience)
    {
        EndSeek(true);
    }
}

void StateActionEvent::EndSeek(bool PutsThere)
{
    static constexpr float kAbove = 1.0f;
    static constexpr float kDepth = 10.0f; // 0x140AC06B0

    m_Way = Way::There;
    m_Player.SetLastingSpeedRate(1.0f);

    if (PutsThere)
    {
        const CVector& Goal = m_Player.GetScriptAction().m_Goal;
        const CVector Here = m_Player.GetPosition();
        CollisionWorld& World = CollisionWorld::GetInstance();
        CVector Place = { Goal.m_X, Goal.m_Y, Goal.m_Z };
        CollisionHit Floor = World.CheckFloor(Place, kAbove, kDepth);

        // A goal that a script gives without a height is looked for from here.
        if (!Floor.m_bHit)
        {
            Place.m_Y = Here.m_Y;
            Floor = World.CheckFloor(Place, kAbove, kDepth);
        }

        CMatrix Matrix = m_Player.GetMatrix();
        Matrix.SetColumn(tp::K_MATH::kTranslationColumn, Floor.m_bHit ? Floor.m_Point : Place);
        m_Player.PlaceAt(Matrix, false);
        m_Player.StopMoving();
    }

    m_Player.FinishScriptAction();
}

void StateActionEvent::BeginLook(void)
{
    static constexpr float kEvenTurn = 0.1f;            // radians, less than that is done without lifting a foot
    static constexpr float kFurthestStep = 0.75f * kPi; // 0x140C30A40
    static constexpr float kStepAngle = 0.5f * kPi;     // that stay_rotate_l and stay_rotate_r turn; the other two go right round
    static constexpr float kDamping = 0.35f;
    static constexpr float kLeastTurn = 0.01f;

    const ScriptAction& Action = m_Player.GetScriptAction();
    const float Yaw = m_Player.GetYaw();
    const float ToGo = std::remainder(Action.m_Yaw - Yaw, 2.0f * kPi);
    const float Angle = std::fabs(ToGo);
    m_Player.GetController().m_BodyUse = BodyUse::State;
    m_TurnRate = 1.0f;

    if (Action.m_Ignored >= 0.0f && Angle <= Action.m_Ignored * kRadiansPerDegree)
    {
        m_Player.PlayAction("stay_rotate_f");
        m_Turn = Turn::Damped;
        m_Damped.m_Value = Yaw;
        m_Damped.m_Goal = Action.m_Yaw;
        m_Damped.m_Rate = kDamping;
        m_Damped.m_MinStep = kLeastTurn;
    }
    else if (Angle < kEvenTurn)
    {
        m_Player.PlayAction("stay_rotate_f");
        m_Turn = Turn::Even;
        m_From = Yaw;
    }
    else
    {
        const bool IsStep = Angle < kFurthestStep;
        const char* const pToLeft = IsStep ? "stay_rotate_l" : "stay_turn_l";
        const char* const pToRight = IsStep ? "stay_rotate_r" : "stay_turn_r";

        m_Player.PlayAction(ToGo > 0.0f ? pToLeft : pToRight);
        m_Turn = Turn::ByMotion;
        m_TurnRate = Angle / (IsStep ? kStepAngle : kPi);
    }

    m_Player.SetRootWayRate(m_TurnRate, false);
    m_Player.SetRootTurnRate(m_TurnRate);
}

bool StateActionEvent::UpdateLook(float Seconds)
{
    static constexpr float kEvenSeconds = 0.25f; // 0x140D4F060
    static constexpr float kFramesPerSecond = 60.0f;

    const float Goal = m_Player.GetScriptAction().m_Yaw;
    m_Player.SetRootWayRate(m_TurnRate, false);
    m_Player.SetRootTurnRate(m_TurnRate);

    if (m_Turn == Turn::Even)
    {
        const float Part = std::min((m_Seconds + Seconds) / kEvenSeconds, 1.0f);
        m_Player.SetYaw(m_From + std::remainder(Goal - m_From, 2.0f * kPi) * Part);

        if (Part < 1.0f)
        {
            return false;
        }
    }
    else if (m_Turn == Turn::Damped)
    {
        m_Damped.Step(Seconds * kFramesPerSecond);
        m_Player.SetYaw(m_Damped.m_Value);
    }

    if (m_Player.IsActionPlaying())
    {
        return false;
    }

    if (m_Turn != Turn::Damped)
    {
        m_Player.SetYaw(Goal);
    }

    // What the script asks for in its function waits until now. Without anything new the player is free again.
    m_Player.FinishScriptAction();

    if (m_Player.TakeNextScriptAction())
    {
        Begin();
        return false;
    }

    const bool Talks = TryToTalk();
    m_Player.EndScriptMode();

    return !Talks;
}

bool StateActionEvent::Update(float Seconds)
{
    bool IsOver = false;

    switch (m_Player.GetScriptAction().m_Kind)
    {
    case ScriptAction::Kind::None:
        if (!m_Player.TakeNextScriptAction())
        {
            return !TryToTalk();
        }

        Begin();
        return false;

    case ScriptAction::Kind::Stand:
        TryToTalk();
        break;

    case ScriptAction::Kind::Look:
        IsOver = UpdateLook(Seconds);
        break;

    case ScriptAction::Kind::Seek:
        UpdateSeek();
        break;

    case ScriptAction::Kind::PlayMotion:
        UpdateMotion();
        break;

    default:
        break;
    }

    m_Seconds += Seconds;

    return IsOver;
}

} // namespace snow
