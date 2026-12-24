#include "game/ActorActionBody.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "capgras/Log.h"
#include "game/ActorCrowd.h"
#include "game/ActorMan.h"
#include "game/CCamera.h"
#include "game/CEventMan.h"
#include "game/CGameTask.h"
#include "game/CScriptMan.h"
#include "game/GameSpeed.h"
#include "game/PlayerNeckController.h"
#include "game/ScriptCallbacks.h"
#include "game/StateActionMove.h"

namespace snow
{

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;
using tp::K_MATH::GetDirection;
using tp::K_MATH::GetLength;

static constexpr float kPi = std::numbers::pi_v<float>;
static constexpr float kTurn = 2.0f * kPi;
static constexpr float kFramesPerSecond = 60.0f;

/** @brief How far from a wall a sphere is put, beside its radius. 0x140ABDC10 and 0x140D4F030. */
static constexpr float kSphereGap = 0.001f;
static constexpr float kRayGap = 0.01f;

/** @brief The speed down with which it is held on a floor: a push that nobody sees. 0xBC7F9725 at 0x14066D4C1. */
static constexpr float kHeldDown = -0.0156f;

/** @brief To the nearest whole turn, as retail writes it: -pi to pi. Inlined in 0x14066E0A0 (read). */
static float WrapAngle(float Angle) noexcept
{
    static constexpr float kTurnsPerRadian = 0.15915494f;

    return Angle - static_cast<float>(static_cast<int32_t>((std::copysign(kPi, Angle) + Angle) * kTurnsPerRadian)) * kTurn;
}

/** @brief The same for an angle that may be some turns away. Inlined in 0x14066E0A0 (read). */
static float WrapByRemainder(float Angle) noexcept
{
    const float Rest = std::fmod(Angle, kTurn);

    return Rest > kPi ? Rest - kTurn : Rest < -kPi ? Rest + kTurn : Rest;
}

static CVector WithoutHeight(const CVector& Vector) noexcept { return { Vector.m_X, 0.0f, Vector.m_Z }; }
static CVector OnlyHeight(const CVector& Vector) noexcept { return { 0.0f, Vector.m_Y, 0.0f }; }

/** @brief How far the stick is out, 0 to 1. */
static float GetStickLength(const CVector& Stick) noexcept { return std::min(GetLength(Stick), 1.0f); }

ActorActionBody::ActorActionBody(void) : ActorActionModel(*this), m_GlobalState(*this), m_pState(std::make_unique<StateActionMove>(*this))
{
    m_Rates.fill(1.0f);
    m_FrameRates.fill(1.0f);
    m_StateRates.fill(1.0f);
    m_pState->OnStart();
}

void ActorActionBody::SetRunnerSpec(const RunnerSpec& Spec) noexcept
{
    m_pSpec = &Spec;
    m_SideStep.m_Rate = Spec.m_LeanSideRate;
    m_LeanTurn.m_Rate = Spec.m_LeanTurnRate;
    m_WaistOffset = { 0.0f, Spec.m_WaistHeight, 0.0f };
    m_Radius = Spec.m_ActorRadius;
}

void ActorActionBody::ForceStick(const CVector& Direction) noexcept
{
    m_Stick = Direction;
    m_WeightedStick = Direction;
}

void ActorActionBody::StandStill(void) noexcept
{
    m_Speed = {};
    m_LastStick = {};
    StopRise();
}

void ActorActionBody::StopRise(void) noexcept
{
    m_RiseSpeed = 0.0f;
    m_FallDepth = 0.0f;
    m_StuckTime = 0.0f;
    m_bHasLanded = false;
}

void ActorActionBody::SetVerticalSpeed(float Speed, float Seconds, bool IsOnlyInAir) noexcept
{
    m_HeldRise = { Speed, Seconds, IsOnlyInAir };

    if (!IsOnlyInAir || m_AirTime > 0.0f)
    {
        StopRise();
        m_RiseSpeed = Speed;
    }
}

void ActorActionBody::SetLastingSpeedRate(float Value) noexcept
{
    m_LastingSpeedRate = Value;
    GetMotionWork().SetLastingSpeed(Value);
}

void ActorActionBody::SetStick(const CVector& Direction) noexcept
{
    m_Stick = Direction;
    m_WeightedStick = Direction * GetRate(Rate::Stick);
}

void ActorActionBody::OnActionStart(const char* Name) noexcept
{
    ActorActionModel::OnActionStart(Name);

    m_bModeHasTakenOver = m_bPlaysMode && !m_ModePrefix.empty();

    if (m_bModeHasTakenOver)
    {
        return; // the state's action goes on, and all that it has asked for
    }

    m_ModePrefix.clear();
    m_pForcedInput = nullptr;
    EndActionPushes(command::OuterPower::Scope::Action);
    m_ActionCamera.EndAction();
    m_GroundBlood.End();
    GameSpeed::GetInstance().End(GameSpeed::Until::Action);

    if (m_WeaponAfterAction)
    {
        SetWeaponInHand(*m_WeaponAfterAction);
        m_WeaponAfterAction.reset();
    }

    if (player_neck_controller* const pNeck = GetNeck())
    {
        pNeck->SetActive(player_neck_controller::Switch::Action, true, false);
        pNeck->SetSpeed(1.0f);
    }

    m_Hits.EndAction();
    m_HitStatus.End(HitStatus::Scope::Action);
    m_Controller.m_Cancel.EndAction();
    m_Controller.m_bOutOfJump = false;
    m_Controller.m_bIsBeginning = false;
    m_Controller.m_Setting = m_bActionSetsMove ? MoveSetting::ByStick : m_Controller.m_Setting;
    m_Controller.m_bMayNotJump = m_Controller.m_bMayNotJump && !m_bActionForbidsJump;
    m_bActionSetsMove = false;
    m_bActionForbidsJump = false;
    m_Rates.fill(1.0f);
    m_HeldRise = {};
    m_bBrakesAtOnce = false;
    m_GroundDirection = SpeedDirection::ByFacing;
    m_AirDirection = SpeedDirection::OfStage;
    m_BodyTurn = BodyTurn::ByMovement;
    GetMotionWork().SetSpeed(1.0f);
}

void ActorActionBody::SetMayJump(bool Value) noexcept
{
    m_Controller.m_bMayNotJump = !Value;
    m_bActionForbidsJump = !Value;
}

void ActorActionBody::SetMoveSetting(MoveSetting Value) noexcept
{
    m_Controller.m_Setting = Value;
    m_bActionSetsMove = true;
}

bool ActorActionBody::IsFastDash(void) const noexcept
{
    return m_pSpec != nullptr && m_pSpec->m_FastDashTime >= 0.0f && m_Controller.m_DashTime >= m_pSpec->m_FastDashTime;
}

bool ActorActionBody::IsStickOutForDash(void) const noexcept { return GetStickLength(m_Stick) >= GetDashStage().m_StickLength; }

MoveKind ActorActionBody::GetMoveKind(bool Always) const noexcept
{
    const float Length = GetStickLength(m_WeightedStick);

    if (!Always && m_pSpec->m_Walk.m_StickLength > Length)
    {
        return MoveKind::None;
    }

    switch (m_Controller.m_Setting)
    {
    case MoveSetting::Walk:
        return MoveKind::Walk;

    case MoveSetting::Run:
        return CanRun() ? MoveKind::Run : MoveKind::Walk;

    default:
        return CanRun() && Length >= GetRunStage().m_StickLength ? MoveKind::Run : MoveKind::Walk;
    }
}

const MoveStage* ActorActionBody::GetMoveStage(bool Always) const noexcept
{
    const bool IsOffGround =
        m_Controller.m_Mode == MoveMode::Jump || m_Controller.m_Mode == MoveMode::SecondJump || m_Controller.m_Mode == MoveMode::Fall;

    // A dash goes on without the stick, but not while it turns round.
    if (IsDashing() && (Always || !IsTurningDash()))
    {
        return &GetDashStage();
    }

    if (IsDashing() || (IsOffGround && m_Controller.m_bDashes))
    {
        return Always || GetStickLength(m_WeightedStick) > 0.0f ? &GetDashStage() : nullptr;
    }

    if (m_Controller.m_Mode == MoveMode::Land && m_Controller.m_bDashes && IsStickOutForDash())
    {
        return &GetDashStage();
    }

    switch (GetMoveKind(Always))
    {
    case MoveKind::Walk:
        return &GetWalkStage();

    case MoveKind::Run:
        return &GetRunStage();

    default:
        return nullptr;
    }
}

const AirStage& ActorActionBody::GetAirStage(void) const noexcept
{
    const bool IsFall = m_Controller.m_Mode == MoveMode::Fall;
    const bool IsSecond = m_Controller.m_Mode == MoveMode::SecondJump || (IsFall && m_Controller.m_bHasJumpedTwice);

    if (m_Controller.m_bDashes && (IsFall || IsSecond || m_Controller.m_Mode == MoveMode::Jump))
    {
        const bool IsFast = IsFastDash();

        return IsSecond ? (IsFast ? m_pSpec->m_SecondFastDashJump : m_pSpec->m_SecondDashJump)
                        : (IsFast ? m_pSpec->m_FastDashJump : m_pSpec->m_DashJump);
    }

    return IsSecond ? m_pSpec->m_SecondJump : GetJumpStage();
}

bool ActorActionBody::CanJump(void) const noexcept
{
    const MoveMode Mode = m_Controller.m_Mode;
    const float LateTime = (IsDashing() ? m_pSpec->m_DashJump : GetJumpStage()).m_LateTime;

    return !m_Controller.m_bMayNotJump && Mode != MoveMode::Jump && Mode != MoveMode::SecondJump && m_Controller.m_JumpCount <= 0 &&
           !m_bHasLanded && LateTime >= m_AirTime;
}

bool ActorActionBody::CanJumpAgain(void) const noexcept
{
    static constexpr int32_t kMostJumps = 2;

    const MoveMode Mode = m_Controller.m_Mode;

    return m_AirTime > 0.0f && !m_Controller.m_bMayNotJump && !m_Controller.m_bHasJumpedTwice && m_Controller.m_JumpCount < kMostJumps &&
           !CanKeepJump() && (Mode == MoveMode::Jump || Mode == MoveMode::Fall);
}

bool ActorActionBody::CanKeepJump(void) const noexcept
{
    const AirStage& Second = m_Controller.m_bDashes ? m_pSpec->m_SecondDashJump : m_pSpec->m_SecondJump;

    return m_Controller.m_Mode == MoveMode::Jump && Second.m_LateTime > m_Controller.m_ModeTime;
}

void ActorActionBody::PrepareExecute(float Seconds)
{
    m_FrameRates.fill(1.0f);
    m_pState->HoldStick();

    // The commands see the motion as the last frame has shown it.
    UpdateActions(Seconds);
    ActorActionModel::PrepareExecute(Seconds);
}

bool ActorActionBody::ExecuteThird(float Seconds)
{
    if (m_pSpec == nullptr)
    {
        return true;
    }

    if (m_pState->Update(Seconds))
    {
        RequestState(std::make_unique<StateActionMove>(*this));
        ChangeState();
    }

    m_HitStatus.Update(Seconds);
    m_GlobalState.Update(Seconds);
    DecideWishes();
    Recover(Seconds);
    AddControlledWay(Seconds);
    AddRootWay(m_WeightedStick);
    AddPushes(Seconds);

    return true;
}

void ActorActionBody::LastUpdate(float Seconds)
{
    if (m_pNextState != nullptr)
    {
        ChangeState();
    }
    else
    {
        m_pState->LastUpdate(Seconds);
    }

    m_Hits.Update(*this, Seconds);

    if (m_AirTime <= 0.0f && m_Controller.m_Mode != MoveMode::SecondJump)
    {
        m_Controller.m_AirCounts = {};
    }

    ActorActionModel::LastUpdate(Seconds);
}

void ActorActionBody::ChangeState(void)
{
    m_pState->OnEnd();
    m_pState = std::move(m_pNextState);
    OnStateChange();
    EndActionPushes(command::OuterPower::Scope::State);
    m_ActionCamera.EndState();
    GameSpeed::GetInstance().End(GameSpeed::Until::State);
    m_Hits.EndState();
    m_HitStatus.End(HitStatus::Scope::State);
    KeepWishes(false);
    ForgetWishes();
    m_Controller.ResetForState();
    m_ModePrefix.clear();
    m_bModeHasTakenOver = false;
    m_pState->OnStart();
    m_Controller.m_GoOnAfter = GoOn::AsItWas;
    m_Controller.m_DodgedTo = ActionStateController::kNoSide;
}

void ActorActionBody::SetModeActions(const char* Prefix, BodyUse Body, bool GoesOn)
{
    m_Controller.m_bBeginsAgain = !GoesOn && (*Prefix == '\0' || m_ModePrefix != Prefix);
    m_ModePrefix = Prefix;
    m_Controller.m_BodyUse = Body;
}

std::string ActorActionBody::GetModeAction(const std::string& Name) const
{
    const std::string Own = m_ModePrefix + "_" + Name;

    return !m_ModePrefix.empty() && HasAction(Own.c_str()) ? Own : Name;
}

bool ActorActionBody::PlayModeAction(const std::string& Name)
{
    m_bPlaysMode = true;
    const bool HasPlayed = PlayAction(GetModeAction(Name).c_str());
    m_bPlaysMode = false;

    return HasPlayed;
}

void ActorActionBody::TellState(uint8_t Flag)
{
    if (m_pState != nullptr)
    {
        m_pState->HandleFlag(Flag);
    }
}

CVector ActorActionBody::GetDirectionAt(float Angle) const noexcept
{
    const CMatrix Turned = m_Matrix * tp::K_MATH::MakeRotationY(WrapAngle(Angle));

    return Turned.GetColumn(tp::K_MATH::kForwardColumn);
}

CVector ActorActionBody::GetForcedStick(const CVector& Stick) const noexcept
{
    if (m_pForcedInput == nullptr || (m_pForcedInput->m_bOnlyWithoutStick != 0 && tp::K_MATH::DotProduct(Stick, Stick) > 0.0f))
    {
        return Stick;
    }

    return GetDirectionAt(m_pForcedInput->m_Angle) * m_pForcedInput->m_Length;
}

void ActorActionBody::Push(const CVector& Speed, float Rate, int32_t Group)
{
    static constexpr size_t kMost = 8; // +0x5FE20

    if (m_Pushes.size() == kMost)
    {
        m_Pushes.erase(m_Pushes.begin());
    }

    PushEntry Entry;
    Entry.m_Speed.m_Value = Speed;
    Entry.m_Speed.m_Rate = Rate;
    Entry.m_Group = Group;
    m_Pushes.push_back(Entry);
}

void ActorActionBody::RemovePushes(int32_t Group) noexcept
{
    std::erase_if(m_Pushes, [Group](const PushEntry& Entry) { return Entry.m_Group == Group; });
}

/** @brief The group of the pushes that come from actions. In 0x140562460. */
static constexpr int32_t kPushedByAction = 2;

void ActorActionBody::PushByAction(const command::OuterPower& Command, const CVector& Direction)
{
    using Scope = command::OuterPower::Scope;

    if (Command.m_Scope > Scope::None)
    {
        return;
    }

    if (Command.m_Scope != Scope::None)
    {
        m_bEndsPushes[static_cast<size_t>(Command.m_Scope)] = true;
    }

    if (Command.m_bReplaces != 0)
    {
        RemovePushes(kPushedByAction);
    }

    Push(Direction * Command.m_Speed, Command.m_Rate, kPushedByAction);
}

void ActorActionBody::EndActionPushes(command::OuterPower::Scope Scope) noexcept
{
    if (std::exchange(m_bEndsPushes[static_cast<size_t>(Scope)], false))
    {
        RemovePushes(kPushedByAction);
    }
}

void ActorActionBody::AddPushes(float Seconds) noexcept
{
    static constexpr float kNothing = 0.0005f; // 0x14066F480, squared
    static constexpr float kHalf = 0.5f;       // the numbers are for thirty frames in a second

    std::erase_if(m_Pushes,
                  [](const PushEntry& Entry) { return tp::K_MATH::DotProduct(Entry.m_Speed.m_Value, Entry.m_Speed.m_Value) <= kNothing; });

    if (m_Pushes.empty())
    {
        return;
    }

    const float Frames = GetRate(Rate::Time) * Seconds * kFramesPerSecond;
    CVector Sum;

    for (PushEntry& Entry : m_Pushes)
    {
        Sum = Sum + Entry.m_Speed.m_Value;

        if (std::exchange(Entry.m_bFades, !Entry.m_bFades))
        {
            Entry.m_Speed.Step(Frames);
        }
    }

    AddWay(Sum * (GetRate(Rate::Push) * Frames * kHalf));
}

void ActorActionBody::SetYaw(float Yaw) noexcept
{
    const CVector Place = GetPosition();
    CMatrix Matrix = tp::K_MATH::MakeRotationY(Yaw);
    Matrix.SetColumn(tp::K_MATH::kTranslationColumn, Place);
    SetMatrix(Matrix);
}

bool ActorActionBody::IsJustMoving(void) const noexcept { return dynamic_cast<const StateActionMove*>(m_pState.get()) != nullptr; }

float ActorActionBody::GetYaw(void) const noexcept
{
    const CVector Forward = m_Matrix.GetColumn(tp::K_MATH::kForwardColumn);

    return std::atan2(Forward.m_X, Forward.m_Z);
}

float ActorActionBody::GetTurnSpeed(void) const noexcept
{
    const MoveStage* const pStage = GetMoveStage(true);
    const float AirRate = m_AirTime > 0.0f ? GetAirStage().m_TurnRate : 1.0f;

    return pStage != nullptr ? GetRate(Rate::TurnSpeed) * (AirRate * pStage->m_TurnSpeed) : 0.0f;
}

void ActorActionBody::AddControlledWay(float Seconds) noexcept
{
    const float OwnSeconds = GetRate(Rate::Time) * Seconds;
    m_WeightedStick = m_Stick * GetRate(Rate::Stick);

    if (m_Controller.m_bStaysInPlace || m_bStaysInPlace)
    {
        const CVector LastStick = m_LastStick;
        StandStill();
        m_LastStick = LastStick;
        m_TurnStep = UpdateTurn(OwnSeconds);
        AddWay({});

        return;
    }

    const CVector Way = GetControlledWay(OwnSeconds);
    m_TurnStep = UpdateTurn(OwnSeconds);
    AddWay(Way);
}

CVector ActorActionBody::GetControlledWay(float Seconds) noexcept
{
    if (GetLength(m_WeightedStick) > 0.0f)
    {
        m_LastStick = GetDirection(m_WeightedStick);
    }

    CVector Way = UpdateSpeed(Seconds);
    Way.m_Y = UpdateRise(Seconds);

    return Way;
}

float ActorActionBody::GetBraking(void) const noexcept
{
    const MoveStage* const pStage = GetMoveStage(true);
    const float Own = m_AirTime > 0.0f ? GetAirStage().m_Braking : pStage != nullptr ? pStage->m_Braking : 0.0f;

    return GetRate(Rate::Braking) * Own;
}

CVector ActorActionBody::UpdateSpeed(float Seconds) noexcept
{
    const bool IsOverFloor = m_AirTime > 0.0f;
    const AirStage& Air = GetAirStage();
    const MoveStage* const pAsked = GetMoveStage(false);
    const MoveStage* const pStage = GetMoveStage(true);
    const float TopSpeed = (IsOverFloor ? Air.m_SpeedRate : 1.0f) * (pAsked != nullptr ? pAsked->m_Speed : 0.0f) * GetRate(Rate::TopSpeed) *
                           m_LastingSpeedRate;
    const float Before = GetLength(m_Speed);
    const float OwnAcceleration = IsOverFloor ? Air.m_Acceleration : pStage != nullptr ? pStage->m_Acceleration : 0.0f;
    const float Added = GetRate(Rate::Acceleration) * OwnAcceleration * GetRate(Rate::Stick) * Seconds;
    const float Braking = IsTurningDash() ? GetRate(Rate::Braking) * GetDashStage().m_StopBraking : GetBraking();
    const SpeedDirection InAir = m_AirDirection == SpeedDirection::OfStage ? Air.m_Direction : m_AirDirection;

    if (GetStickLength(m_WeightedStick) > 0.0f)
    {
        switch (IsOverFloor ? InAir : m_GroundDirection)
        {
        case SpeedDirection::ByStick:
            m_Speed = GetDirection(m_WeightedStick) * (Added + Before);
            break;

        case SpeedDirection::ByFacing:
            m_Speed = m_Matrix.GetColumn(tp::K_MATH::kForwardColumn) * (Added + Before);
            break;

        case SpeedDirection::Added:
            m_Speed = GetDirection(m_WeightedStick) * Added + m_Speed;
            break;

        default:
            break;
        }
    }

    if (TopSpeed < Before)
    {
        // Slower, but in the direction that it has now.
        m_Speed = GetDirection(m_Speed) * std::max(TopSpeed, m_bBrakesAtOnce ? TopSpeed : Before - Braking * Seconds);
    }
    else if (GetLength(m_Speed) > TopSpeed)
    {
        m_Speed = GetDirection(m_Speed) * TopSpeed;
    }

    return m_Speed * Seconds;
}

float ActorActionBody::UpdateRise(float Seconds) noexcept
{
    static constexpr float kEarthGravity = -9.8f; // metres a second squared
    static constexpr float kFastestFall = -60.0f; // metres a second

    if (m_HeldRise.m_Seconds > 0.0f)
    {
        SetVerticalSpeed(m_HeldRise.m_Speed, m_HeldRise.m_Seconds - Seconds, m_HeldRise.m_bOnlyInAir);
    }

    const float Gravity = GetRate(Rate::Gravity) * kEarthGravity * m_pSpec->m_Gravity;
    m_RiseSpeed = std::max(Gravity * Seconds + m_RiseSpeed, kFastestFall);

    return m_RiseSpeed * Seconds;
}

/**
 * @brief Near its goal it turns by a part of what is left, sixty times a second. Inlined in 0x14066E0A0 (read).
 *
 * Differs from retail on purpose: there it is as many steps as the frame has whole sixtieths. Retail's frames have at least one; ours can be
 * shorter, and with no step at all the turn would stop before its goal. So all of them are one, and a part of a step counts as well.
 */
static float ApproachAngle(float From, float To, float Part, float Steps) noexcept
{
    float Left = To - From;

    if (std::fabs(Left) >= kPi)
    {
        Left += Left <= 0.0f ? kTurn : -kTurn;
    }

    return WrapByRemainder(Left * (1.0f - std::pow(1.0f - Part, Steps)) + From);
}

float ActorActionBody::UpdateTurn(float Seconds) noexcept
{
    static constexpr float kStepsToGoal = 3.0f; // nearer than so many steps it slows down
    static constexpr float kNearestSteps = 2.0f;
    static constexpr float kSlowPart = 0.2f;
    static constexpr float kFastPart = 0.1f;

    m_TurnRate = 0.0f;

    if (Seconds <= 0.0f)
    {
        return 0.0f;
    }

    const float Yaw = GetYaw();
    float Goal = Yaw;

    // Where the stick points, or where it slides to. Whoever stands turns to the stick only while a motion takes them along.
    CVector Direction = m_Speed;

    if (m_GroundDirection == SpeedDirection::ByFacing || (GetLength(m_Speed) <= 0.0f && GetRootWayRate() != 0.0f))
    {
        Direction = m_Stick;
    }

    if (GetMoveKind(false) != MoveKind::None && GetLength(Direction) > 0.0f)
    {
        Direction = GetDirection(Direction);
        Goal = std::atan2(Direction.m_X, Direction.m_Z);
    }

    float ToGo = Goal - Yaw;

    if (std::fabs(ToGo) >= kPi)
    {
        ToGo += ToGo <= 0.0f ? kTurn : -kTurn;
    }

    const MoveStage* const pStage = GetMoveStage(true);

    if (pStage != nullptr && pStage->m_Direction != SpeedDirection::ByStick && ToGo * m_AngleToGo < 0.0f)
    {
        m_TurnSpeed = 0.0f;
    }

    const bool IsOverFloor = m_AirTime > 0.0f;
    const float Wanted = std::min(GetTurnSpeed(), std::fabs(ToGo / Seconds));

    if (Wanted > m_TurnSpeed)
    {
        const float AirRate = IsOverFloor ? GetAirStage().m_TurnAccelerationRate : 1.0f;
        const float Acceleration = pStage != nullptr ? GetRate(Rate::TurnAcceleration) * (AirRate * pStage->m_TurnAcceleration) : 0.0f;
        m_TurnSpeed = Acceleration > 0.0f ? std::min(Acceleration * Seconds + m_TurnSpeed, Wanted) : Wanted;
    }
    else if (m_TurnSpeed > Wanted)
    {
        const float AirRate = IsOverFloor ? GetAirStage().m_TurnBrakingRate : 1.0f;
        const float Braking = pStage != nullptr ? GetRate(Rate::TurnBraking) * (AirRate * pStage->m_TurnBraking) : 0.0f;
        m_TurnSpeed = Braking > 0.0f ? std::max(m_TurnSpeed - Braking * Seconds, Wanted) : Wanted;
    }

    if (m_BodyTurn != BodyTurn::ByMovement)
    {
        const bool IsWithCamera = m_BodyTurn == BodyTurn::WithCamera;
        Goal = IsWithCamera ? CCamera::GetYawOf(CameraManager::GetInstance().GetMatrix().GetColumn(tp::K_MATH::kForwardColumn)) : Yaw;
        m_TurnSpeed = IsWithCamera ? m_pSpec->m_CameraTurnSpeed_maybe : GetTurnSpeed();
        ToGo = WrapAngle(Goal - Yaw);
    }

    const float Step = Seconds * m_TurnSpeed;

    if (Step * kStepsToGoal >= std::fabs(ToGo))
    {
        const float Distance = ToGo == 0.0f ? 0.0f : std::clamp(std::fabs(ToGo) / (Step * kNearestSteps), 0.0f, 1.0f);
        Goal = ApproachAngle(Yaw, Goal, Distance * kFastPart + kSlowPart, Seconds * kFramesPerSecond);
    }

    m_AngleToGo = m_BodyTurn == BodyTurn::ByMovement ? ToGo : 0.0f;

    const float Left = WrapAngle(Goal - Yaw);
    const float Next = Left > Step ? Yaw + Step : Left < -Step ? Yaw - Step : Goal;

    const float Turned = WrapByRemainder(WrapAngle(Next) - Yaw);
    m_TurnRate = Turned / Seconds;

    return Turned;
}

uint32_t ActorActionBody::GetWallGroups(void) const noexcept
{
    const uint32_t Floors = m_bFeelsFloors ? ToMask(CollisionGroup::Floor) : 0u;

    return Floors | ToMask(CollisionGroup::Wall) | ToMask(CollisionGroup::CharacterWall);
}

uint32_t ActorActionBody::GetCeilingGroups(void) const noexcept
{
    return ToMask(CollisionGroup::Wall) | ToMask(CollisionGroup::CharacterWall);
}

CVector ActorActionBody::GetWaist(void) const noexcept
{
    // Retail raises or lowers it for a sphere that is not as large as RunnerSpec says; nothing here changes the size.
    return Transform(m_Matrix, { 0.0f, m_pSpec->m_WaistHeight, 0.0f });
}

CVector ActorActionBody::GetShin(void) const noexcept
{
    static constexpr float kShinHeight = 0.38f; // 0x1406706B0

    const CVector Feet = GetPosition();

    return { Feet.m_X, Feet.m_Y + kShinHeight, Feet.m_Z };
}

void ActorActionBody::StopAtWall(const CollisionHit& Wall, const CVector& Direction, float Length, float Radius,
                                 CVector& Next) const noexcept
{
    Next = Wall.m_Point - Direction * (Radius >= Length ? Radius + kRayGap : Radius - kRayGap);
}

/** @brief A wall for those who walk that lies flat has a floor of the other kind there, too: that one's slope counts. In 0x14066BE20. */
static CVector GetSlopeAt(const CollisionHit& Wall, const CVector& Center) noexcept
{
    static constexpr float kLevel = 0.95f;

    if (Wall.m_Group != static_cast<int32_t>(CollisionGroup::CharacterWall) || Wall.m_Normal.m_Y <= kLevel)
    {
        return Wall.m_Normal;
    }

    const CVector Down = Wall.m_Point - Center;
    const float Length = GetLength(Down);
    const CVector Direction = Length > 0.0f ? GetDirection(Down) : CVector{ 0.0f, 0.0f, 1.0f };
    const CollisionHit Floor =
        CollisionWorld::GetInstance().CheckRay(Center, Direction, Length + kRayGap, ToMask(CollisionGroup::CharacterWall));

    return Floor.m_bHit && GetLength(Floor.m_Point - Wall.m_Point) <= kSphereGap ? Floor.m_Normal : Wall.m_Normal;
}

void ActorActionBody::CollideWithCeiling(CVector& Next, float Radius) const noexcept
{
    static constexpr CVector kHead = { 0.0f, 0.2f, 0.0f };
    static constexpr float kSteepest = 0.1f;

    CollisionWorld& World = CollisionWorld::GetInstance();
    const float Length = GetLength(m_Way);
    const CVector Direction = GetDirection(m_Way);

    if (Direction.m_Y > 0.0f)
    {
        const CollisionHit Hit = World.CheckRay(GetWaist() + kHead, Direction, Length, GetCeilingGroups());

        if (Hit.m_bHit && Hit.m_Normal.m_Y <= kSteepest)
        {
            Next = Hit.m_Normal * (Radius + kSphereGap) + Hit.m_Point - kHead;
        }
    }

    const CollisionHit Hit = World.CheckSphere(Next + kHead, Radius, GetCeilingGroups());

    if (Hit.m_bHit && Hit.m_Normal.m_Y <= kSteepest)
    {
        Next = Hit.m_Normal * (Radius + kSphereGap) + Hit.m_Point - kHead;
    }
}

bool ActorActionBody::CollideWithWalls(float Seconds)
{
    static constexpr CVector kKnee = { 0.0f, 0.5f, 0.0f };
    static constexpr CVector kDown = { 0.0f, -1.0f, 0.0f };
    static constexpr float kFloorDepth = 1.0f;
    static constexpr float kLedgeDepth = 0.5f;
    static constexpr float kFlat = 0.7f;
    static constexpr float kStep = 0.1f;
    static constexpr float kFacingWall = -0.15f;
    static constexpr int32_t kPushes = 2;

    CollisionWorld& World = CollisionWorld::GetInstance();
    const float Radius = m_OwnRadius >= 0.0f ? m_OwnRadius : m_pSpec->m_Radius;
    const CVector Waist = GetWaist();
    const bool WasInAir = IsInAir();
    CVector Next = m_Way + Waist;
    bool HasTouched = false;
    m_LastWall = {};

    const auto Go = [&](const CVector& Way)
    {
        SetWay(Way);
        Next = Way + Waist;
    };

    const auto GoTo = [&](const CVector& Place)
    {
        SetWay(Place - Waist);
        Next = Place;
    };

    // A flat place that belongs to a wall and lies above the floor: the top of something that is not to be climbed.
    if (!WasInAir)
    {
        const CVector Knee = m_Way + GetPosition() + kKnee;
        const CollisionHit Floor = World.CheckRay(Knee, kDown, kFloorDepth, ToMask(CollisionGroup::Floor));
        const CollisionHit Ledge = World.CheckRay(Knee, kDown, kLedgeDepth, ToMask(CollisionGroup::Wall));

        if (Ledge.m_bHit && (!Floor.m_bHit || Ledge.m_Point.m_Y > Floor.m_Point.m_Y) && Ledge.m_Normal.m_Y > kFlat &&
            Ledge.m_Point.m_Y - GetPosition().m_Y > kStep)
        {
            HasTouched = true;
            Go({});
            m_bHasWay = false;
        }
    }

    // The middle of the sphere must not go through a wall.
    float Length = GetLength(m_Way);
    CVector Direction = GetDirection(m_Way);
    CollisionHit Hit = Length > 0.0f ? World.CheckRay(Waist, Direction, Length, GetWallGroups()) : CollisionHit();

    if (Hit.m_bHit)
    {
        HasTouched = true;
        m_LastWall = Hit;

        const CVector Normal = WithoutHeight(Hit.m_Normal);
        const CVector Over = WithoutHeight(m_Way);

        // In the air a wall takes the whole way over the ground, and only the way up or down is left. Not seen from the side.
        if (WasInAir && !CGameTask::GetInstance().IsSideView() && GetLength(Normal) > 0.0f && GetLength(Over) > 0.0f &&
            tp::K_MATH::DotProduct(GetDirection(Over), GetDirection(Normal)) < kFacingWall)
        {
            Go(OnlyHeight(m_Way));
            Length = GetLength(m_Way);
            Direction = GetDirection(m_Way);
            Hit = Length > 0.0f ? World.CheckRay(Waist, Direction, Length, GetWallGroups()) : CollisionHit();
        }

        if (Hit.m_bHit)
        {
            StopAtWall(Hit, Direction, Length, Radius, Next);
            GoTo(Next);
        }
    }

    // Nor the shins, which find what the sphere is too high for.
    if (!WasInAir && GetLength(m_Way) > 0.0f && World.CheckRay(GetShin(), GetDirection(m_Way), GetLength(m_Way), GetWallGroups()).m_bHit)
    {
        HasTouched = true;
        Go(OnlyHeight(m_Way));
    }

    // Then the sphere itself. Not built: boxes and cranks that carry or lift the player, 0x1406C20F0 and 0x1406C23C0 (read).
    for (int32_t Push = 0; Push < kPushes; ++Push)
    {
        const CollisionHit Touched = World.CheckSphere(Next, Radius, GetWallGroups());

        if (!Touched.m_bHit)
        {
            break;
        }

        if (IsInAir())
        {
            Next = GetSlopeAt(Touched, Next) * (Radius + kSphereGap) + Touched.m_Point;
        }
        else if (!PushOverGround(Next, Touched, Radius + kSphereGap))
        {
            Next = Waist;
        }

        HasTouched = true;
        m_LastWall = Touched;
        GoTo(Next);
        OnWall(Touched);
    }

    if (IsInAir())
    {
        CVector UnderCeiling = Next;
        CollideWithCeiling(UnderCeiling, Radius);

        if (GetLength(UnderCeiling - Next) > 0.0f)
        {
            HasTouched = true;
            GoTo(UnderCeiling);
        }
    }

    // Whatever has come out of this must not lead through a wall either.
    Hit = World.CheckRay(Waist, GetDirection(m_Way), GetLength(m_Way) + kRayGap, GetWallGroups());

    if (Hit.m_bHit)
    {
        m_LastWall = Hit;
        SetWay({});
        m_bHasWay = false;
    }

    if (m_bFeelsFloors)
    {
        CollideWithFloor(Seconds);
    }

    LookForDeadlyGround();

    return HasTouched;
}

void ActorActionBody::LookForDeadlyGround(void)
{
    static constexpr CVector kOver = { 0.0f, 1.0f, 0.0f }; // 0x140D4F0E0
    static constexpr float kBehind = 0.001f;               // 0x140AF7DE0
    static constexpr int32_t kOnlyAChasm_maybe = 100;      // retail asks whether falls are deadly, and does nothing with it
    static constexpr int32_t kNone = 0xFF;

    CollisionWorld& World = CollisionWorld::GetInstance();
    const uint32_t Trigger = ToMask(CollisionGroup::Trigger);
    const CVector From = GetPosition();
    const CVector To = From + m_Way;
    CollisionHit Hit = World.CheckLine(From, To, Trigger);

    if (!Hit.m_bHit)
    {
        Hit = World.CheckLine(To + kOver, To, Trigger);
    }

    if (const float Half = GetLength(m_Way) * 0.5f; !Hit.m_bHit && Half > 0.0f)
    {
        const CVector Direction = GetDirection(m_Way);

        if (const CollisionHit Near = World.CheckSphere(From + Direction * Half, Half, Trigger); Near.m_bHit)
        {
            // Not if there is a wall or a floor between.
            const uint32_t Solid = ToMask(CollisionGroup::Floor) | ToMask(CollisionGroup::Wall);
            Hit = World.CheckLine(From - Direction * kBehind, Near.m_Point, Solid).m_bHit ? CollisionHit() : Near;
        }
        else if (IsInAir())
        {
            Hit = World.CheckLine(GetWaist() + m_Way, To, Trigger);
        }
    }

    if (Hit.m_bHit && Hit.m_Number != 0 && Hit.m_Number != kNone && Hit.m_Number != kOnlyAChasm_maybe)
    {
        OnDeadlyGround(Hit);
    }
}

void ActorActionBody::TellScripts(int32_t Message) const { ScriptCallbacks::GetInstance().AnnounceMessage(Message); }

void ActorActionBody::OnFloorWithNumber(const CollisionHit& Floor)
{
    static constexpr int32_t kFloorOfScript = 100;
    static constexpr int32_t kAnyFloor = 0xFF;
    static constexpr int32_t kIsOnFloorOfScript = 160; // to the scripts, in every frame until they do something

    const bool IsOfActor = CActor::Find({ Floor.m_Owner.m_Index, Floor.m_Owner.m_Serial }) != nullptr;

    // Retail also lets it be while a StateActionSpecial goes on (+0x6B920). Of those only StateActionDrawn matters, and OnDeadlyGround asks
    // for that one.
    if (Floor.m_Number == 0 || Floor.m_Number == kAnyFloor || IsOfActor || CScriptMan::GetInstance().GetPause() != 0 ||
        CEventMan::GetInstance().IsRunning())
    {
        return;
    }

    if (Floor.m_Number != kFloorOfScript)
    {
        OnDeadlyGround(Floor);
    }
    else if (IsAlive())
    {
        TellScripts(kIsOnFloorOfScript);
    }
}

bool ActorActionBody::CollideWithFloor(float Seconds)
{
    static constexpr float kAbove = 0.8f;
    static constexpr float kDepth = 2.5f;
    static constexpr float kTolerance = 0.05f;
    static constexpr float kToleranceDown = 0.25f; // on the way down a slope
    static constexpr float kToleranceOnLadder = 0.01f;
    static constexpr float kNoFloorDistance = 3.5f;
    static constexpr float kStuckTime = 5.0f;     // seconds just above a floor
    static constexpr float kLostTime = 7.0f;      // or above none, without moving
    static constexpr float kLongLostTime = 14.0f; // or even while moving
    static constexpr float kStandsStill = 0.1f;   // metres a frame
    static constexpr float kFalls = 0.001f;
    static constexpr int32_t kAnyFloor = 0xFF;
    static constexpr float kDeeper = 100.0f; // 0x140D4F0B8, metres

    CollisionWorld& World = CollisionWorld::GetInstance();
    const float AirTimeBefore = m_AirTime;
    const CVector From = GetPosition();
    const CVector To = m_Way + From;
    const float Above = std::max(From.m_Y - To.m_Y + kAbove, kAbove);
    const CollisionHit Below = World.CheckFloor(To, Above, Above + kDepth);
    bool HasFloor = false;

    const auto Land = [&](const CollisionHit& Floor)
    {
        if (m_FloorDistance != 0.0f || IsInAir())
        {
            OnLanding(Floor);
            m_FloorDistance = 0.0f;
        }

        m_RiseSpeed = kHeldDown;
    };

    if (Below.m_bHit)
    {
        const float ToleranceOnFoot = !IsInAir() && m_RiseSpeed < 0.0f ? kToleranceDown : kTolerance;
        const float Tolerance = (IsOnLadder() ? kToleranceOnLadder : ToleranceOnFoot) * (Seconds * kFramesPerSecond);

        // Where it is taken back to is not to be behind a wall for those who walk.
        if ((Below.m_Number == 0 || Below.m_Number == kAnyFloor) &&
            !World.CheckLine({ To.m_X, To.m_Y + Above, To.m_Z }, Below.m_Point, ToMask(CollisionGroup::CharacterWall)).m_bHit)
        {
            m_FloorPoint = Below.m_Point;
            m_FloorNormal = Below.m_Normal;
        }

        if (Below.m_Point.m_Y > To.m_Y - Tolerance)
        {
            m_Floor = Below;

            if (m_RiseSpeed <= 0.0f)
            {
                SetWay(Below.m_Point - From);
                Land(Below);
            }

            OnFloorWithNumber(Below);
            HasFloor = true;
        }
        else
        {
            m_FloorDistance = To.m_Y - Below.m_Point.m_Y;

            if (m_StuckTime > kStuckTime)
            {
                m_Floor = m_Floor.m_bHit ? m_Floor : Below;

                if (m_RiseSpeed <= 0.0f)
                {
                    SetWay(m_Floor.m_Point - From);
                    Land(Below);
                }

                HasFloor = true;
            }
        }
    }
    else
    {
        m_FloorDistance = kNoFloorDistance;

        const bool IsLost = m_StuckTime > kLongLostTime || (m_StuckTime > kLostTime && GetLength(m_LastWay) < kStandsStill);

        if (IsLost && m_Floor.m_bHit)
        {
            CMatrix Back;
            Back.SetColumn(tp::K_MATH::kTranslationColumn, m_Floor.m_Point);
            PlaceAt(Back, false);
            OnLanding(m_Floor);
            m_FloorDistance = 0.0f;
            m_RiseSpeed = kHeldDown;
            m_StuckTime = 0.0f;
        }
    }

    m_StuckTime = HasFloor ? 0.0f : m_StuckTime;

    if (m_FloorDistance == 0.0f)
    {
        m_AirTime = 0.0f;
        m_FallDepth = 0.0f;
        m_RiseSpeed = 0.0f;
    }
    else
    {
        m_FallDepth += std::max(-m_Way.m_Y, 0.0f);
        m_AirTime += Seconds;
        m_StuckTime += Seconds;

        if (-m_Way.m_Y > kFalls)
        {
            m_FallenWay -= m_Way.m_Y;

            if (IsAlive() && m_FallenWay > GetDeadlyFall() + kDeeper)
            {
                OnDeadlyFall();
            }
        }
        else
        {
            m_FallenWay = 0.0f;
        }
    }

    m_bHasLanded = AirTimeBefore > 0.0f && m_AirTime <= 0.0f;

    return HasFloor;
}

/** @brief The part of the way from From to To. Inlined in 0x1406735C0 (read). */
static float GetPart(float Value, float From, float To) noexcept
{
    return Value <= From ? 0.0f : Value >= To ? 1.0f : (Value - From) / (To - From);
}

void ActorActionBody::StandUpright(bool AtOnce) noexcept
{
    m_SideStep.m_Goal = 0.0f;
    m_LeanTurn.m_Goal = 0.0f;
    m_Lean.m_Goal = 0.0f;

    if (AtOnce)
    {
        m_SideStep.m_Value = 0.0f;
        m_LeanTurn.m_Value = 0.0f;
        m_Lean.m_Value = 0.0f;
    }
}

void ActorActionBody::UpdateLean(float Seconds) noexcept
{
    static constexpr float kLeastRate = 0.001f;

    const MoveStage* const pStage = m_bMayLean ? GetMoveStage(false) : nullptr;

    if (pStage == nullptr || pStage->m_LeanAngle <= 0.0f || GetLength(m_Speed) < pStage->m_LeanLeastSpeed)
    {
        StandUpright(false);
        m_Lean.m_Rate = m_pSpec->m_LeanEndRate;
    }
    else
    {
        m_LeanTurn.m_Goal = m_TurnStep;

        // It leans to the inside of the turn, the more the faster it turns.
        const float Part = GetPart(std::fabs(m_LeanTurn.m_Value), pStage->m_LeanFrom * Seconds, pStage->m_LeanTo * Seconds);
        const float Goal = std::copysign(Part * pStage->m_LeanAngle, m_LeanTurn.m_Value > 0.0f ? -1.0f : 1.0f);
        const float Lean = m_Lean.m_Value;
        const bool GoesBack = Lean * Goal >= 0.0f ? std::fabs(Lean) > std::fabs(Goal) : Part <= 0.0f;
        const float ByAngle = GetPart(std::fabs(Lean), 0.0f, pStage->m_LeanFullAngle);
        const float Back = pStage->m_LeanBackRate * (pStage->m_bLeanBackEvenly != 0 ? 1.0f : ByAngle);
        m_Lean.m_Goal = Goal;
        m_Lean.m_Rate = std::max(pStage->m_LeanRate + (GoesBack ? -Back : pStage->m_LeanFurtherRate * ByAngle), kLeastRate);

        const float SideStep = GetPart(std::fabs(Lean), 0.0f, pStage->m_LeanAngle) * pStage->m_LeanSideStep;
        m_SideStep.m_Value = Lean < 0.0f ? -SideStep : SideStep;
        m_SideStep.m_Goal = m_SideStep.m_Value;
    }

    const float Frames = Seconds * kFramesPerSecond;
    m_SideStep.Step(Frames);
    m_LeanTurn.Step(Frames);
    m_Lean.Step(Frames);
}

CMatrix ActorActionBody::GetModelPlace(void) const noexcept
{
    if (m_Lean.m_Value == 0.0f && m_SideStep.m_Value == 0.0f)
    {
        return GetMatrix();
    }

    CMatrix Lean = tp::K_MATH::MakeRotationZ(m_Lean.m_Value);
    Lean.SetColumn(tp::K_MATH::kTranslationColumn, { m_SideStep.m_Value, 0.0f, 0.0f });

    return GetMatrix() * Lean;
}

/** @brief How often its own length a way has to go to touch a sphere; none, or a negative one, if it does not. 0x14066B930 (read). */
static float GetEntry(const CVector& Center, float Radius, const CVector& From, const CVector& Way) noexcept
{
    static constexpr float kNever = -1.0f;

    const CVector Between = From - Center;
    const float Along = tp::K_MATH::DotProduct(Way, Between);
    const float Square = tp::K_MATH::DotProduct(Way, Way);
    const float Inside = Along * Along - (tp::K_MATH::DotProduct(Between, Between) - Radius * Radius) * Square;

    return Inside < 0.0f || Square <= 0.0f ? kNever : (-Along - std::sqrt(Inside)) / Square;
}

/**
 * @brief Not built: a blow or a dash that stops where it touches the one that is aimed at (+0x5FE1B); a ray ahead of very fast ones
 * (+0x62C02).
 */
void ActorActionBody::GoRoundActors(float Seconds)
{
    static constexpr float kLeastPart = 0.2f;               // 0x140ABEBE4, of the way that is left against a lighter one,
    static constexpr float kPartPerKilogram_maybe = 0.015f; // and by how much heavier than that one it is

    ActorCrowd Crowd = ActorCrowd::Find(GetPosition() + m_Way, *this);

    if (Crowd.IsEmpty() || !IsSolid())
    {
        return;
    }

    const float Rise = m_Way.m_Y;
    const float Radius = GetRadius();
    CActor& Nearest = *Crowd.GetNear().front();

    if (!Nearest.IsTouching(GetWaist() + m_Way, Radius))
    {
        return;
    }

    Nearest.OnTouch(*this);
    OnTouch(Nearest);

    const float Heavier = GetWeight() - Nearest.GetWeight();

    if (tp::K_MATH::DotProduct(Nearest.GetPosition() - GetPosition(), m_Way) > 0.0f && Heavier > 0.0f)
    {
        SetWay(m_Way * std::min(Heavier * kPartPerKilogram_maybe + kLeastPart, 1.0f));
    }

    if (Crowd.MakeRoom(*this))
    {
        Crowd.MovePushed(Seconds, ActorMan::GetInstance().GetFrame());
    }

    SetWay(SlideAlong(Crowd) ? CVector{ m_Way.m_X, Rise, m_Way.m_Z } : CVector{ 0.0f, Rise, 0.0f });
}

/** @brief Up to the first one that is still ahead of it. If that brings it to another one it does not go at all. In 0x140671680. */
bool ActorActionBody::SlideAlong(const ActorCrowd& Crowd) noexcept
{
    static constexpr float kGap = 0.01f; // 0x140D4F030

    const std::vector<CActor*>& Near = Crowd.GetNear();
    const float Radius = GetRadius();
    const CVector Waist = GetWaist();
    const CVector Ahead = GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
    bool HasStopped = false;

    for (size_t Index = 0; Index < Near.size(); ++Index)
    {
        const CActor& Other = *Near[Index];
        const CVector To = Other.GetPosition() - GetPosition();

        if (!Other.IsSolid() || !Other.IsTouching(Waist + m_Way, Radius) || tp::K_MATH::DotProduct(Ahead, To) <= 0.0f ||
            tp::K_MATH::DotProduct(To, m_Way) <= 0.0f)
        {
            continue;
        }

        const float Part = GetEntry(Other.GetWaist(), Other.GetRadius() + Radius + kGap, Waist, m_Way);

        if (HasStopped || Part <= 0.0f || Part >= 1.0f)
        {
            return false;
        }

        SetWay(m_Way * Part);
        HasStopped = true;
        Index = static_cast<size_t>(-1); // from the first one again
    }

    return true;
}

void ActorActionBody::UpdateModel(float Seconds)
{
    if (m_pSpec != nullptr)
    {
        if (CollidesWithLevel())
        {
            GoRoundActors(Seconds);
            CollideWithWalls(Seconds);
        }

        if (m_TurnStep != 0.0f)
        {
            const CVector Place = GetPosition();
            m_Matrix = tp::K_MATH::MakeRotationY(m_TurnStep) * m_Matrix;
            m_Matrix.SetColumn(tp::K_MATH::kTranslationColumn, Place);
        }

        UpdateLean(Seconds);
    }

    ApplyWay();
    ActorActionModel::UpdateModel(Seconds);
}

} // namespace snow
