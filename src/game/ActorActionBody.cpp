#include "game/ActorActionBody.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "capgras/Log.h"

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

ActorActionBody::ActorActionBody(void) : ActorActionModel(*this), m_MoveState(*this) { m_Rates.fill(1.0f); }

void ActorActionBody::SetStick(const CVector& Direction) noexcept
{
    m_Stick = Direction;
    m_WeightedStick = Direction * GetRate(Rate::Stick);
}

void ActorActionBody::OnActionStart(const char* Name) noexcept
{
    ActorActionModel::OnActionStart(Name);

    m_Controller.m_bIsBeginning = false;
    m_Controller.m_Setting = MoveSetting::ByStick;
    m_Rates.fill(1.0f);
    m_bBrakesAtOnce = false;
    m_GroundDirection = SpeedDirection::ByFacing;
    m_AirDirection = SpeedDirection::OfStage;
    m_bMayJump = true;
    GetMotionWork().SetSpeed(1.0f);
}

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
        return CanRun() && Length >= m_pSpec->m_Run.m_StickLength ? MoveKind::Run : MoveKind::Walk;
    }
}

const MoveStage* ActorActionBody::GetMoveStage(bool Always) const noexcept
{
    // Retail looks at the mode first: a dash, and what follows it in the air, has a stage of its own.
    switch (GetMoveKind(Always))
    {
    case MoveKind::Walk:
        return &m_pSpec->m_Walk;

    case MoveKind::Run:
        return &m_pSpec->m_Run;

    default:
        return nullptr;
    }
}

const AirStage& ActorActionBody::GetAirStage(void) const noexcept
{
    const bool IsSecond =
        m_Controller.m_Mode == MoveMode::SecondJump || (m_Controller.m_Mode == MoveMode::Fall && m_Controller.m_bHasJumpedTwice);

    return IsSecond ? m_pSpec->m_SecondJump : m_pSpec->m_Jump;
}

bool ActorActionBody::CanJump(void) const noexcept
{
    const MoveMode Mode = m_Controller.m_Mode;

    return m_bMayJump && Mode != MoveMode::Jump && Mode != MoveMode::SecondJump && m_Controller.m_JumpCount <= 0 && !m_bHasLanded &&
           m_pSpec->m_Jump.m_LateTime >= m_AirTime;
}

bool ActorActionBody::CanJumpAgain(void) const noexcept
{
    static constexpr int32_t kMostJumps = 2;

    const MoveMode Mode = m_Controller.m_Mode;

    return m_AirTime > 0.0f && m_bMayJump && !m_Controller.m_bHasJumpedTwice && m_Controller.m_JumpCount < kMostJumps && !CanKeepJump() &&
           (Mode == MoveMode::Jump || Mode == MoveMode::Fall);
}

bool ActorActionBody::CanKeepJump(void) const noexcept
{
    return m_Controller.m_Mode == MoveMode::Jump && m_pSpec->m_SecondJump.m_LateTime > m_Controller.m_ModeTime;
}

void ActorActionBody::PrepareExecute(float Seconds)
{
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

    m_MoveState.Update(Seconds);
    capgras::NotBuilt(0x1406CDEC0, "what the other buttons ask of the player: attack, dodge, magic");
    AddControlledWay(Seconds);
    AddRootWay(m_WeightedStick);

    return true;
}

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

CVector ActorActionBody::UpdateSpeed(float Seconds) noexcept
{
    const bool IsOverFloor = m_AirTime > 0.0f;
    const AirStage& Air = GetAirStage();
    const MoveStage* const pAsked = GetMoveStage(false);
    const MoveStage* const pStage = GetMoveStage(true);
    const float TopSpeed = (IsOverFloor ? Air.m_SpeedRate : 1.0f) * (pAsked != nullptr ? pAsked->m_Speed : 0.0f) * GetRate(Rate::TopSpeed);
    const float Before = GetLength(m_Speed);
    const float OwnAcceleration = IsOverFloor ? Air.m_Acceleration : pStage != nullptr ? pStage->m_Acceleration : 0.0f;
    const float Added = GetRate(Rate::Acceleration) * OwnAcceleration * GetRate(Rate::Stick) * Seconds;
    const float Braking = GetRate(Rate::Braking) * (IsOverFloor ? Air.m_Braking : pStage != nullptr ? pStage->m_Braking : 0.0f);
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

    const float Gravity = GetRate(Rate::Gravity) * kEarthGravity * m_pSpec->m_Gravity;
    m_RiseSpeed = std::max(Gravity * Seconds + m_RiseSpeed, kFastestFall);

    return m_RiseSpeed * Seconds;
}

/** @brief Near its goal it turns by a part of what is left, so many times a second. Inlined in 0x14066E0A0 (read). */
static float ApproachAngle(float From, float To, float Part, int32_t Steps) noexcept
{
    float Angle = From;

    for (int32_t Step = 0; Step < Steps; ++Step)
    {
        float Left = To - Angle;

        if (std::fabs(Left) >= kPi)
        {
            Left += Left <= 0.0f ? kTurn : -kTurn;
        }

        Angle = WrapByRemainder(Left * Part + Angle);
    }

    return Angle;
}

float ActorActionBody::UpdateTurn(float Seconds) noexcept
{
    static constexpr float kStepsToGoal = 3.0f; // nearer than so many steps it slows down
    static constexpr float kNearestSteps = 2.0f;
    static constexpr float kSlowPart = 0.2f;
    static constexpr float kFastPart = 0.1f;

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

    const float Step = Seconds * m_TurnSpeed;

    if (Step * kStepsToGoal >= std::fabs(ToGo))
    {
        const float Distance = ToGo == 0.0f ? 0.0f : std::clamp(std::fabs(ToGo) / (Step * kNearestSteps), 0.0f, 1.0f);
        Goal = ApproachAngle(Yaw, Goal, Distance * kFastPart + kSlowPart, static_cast<int32_t>(Seconds * kFramesPerSecond));
    }

    m_AngleToGo = ToGo;

    const float Left = WrapAngle(Goal - Yaw);
    const float Next = Left > Step ? Yaw + Step : Left < -Step ? Yaw - Step : Goal;

    return WrapByRemainder(WrapAngle(Next) - Yaw);
}

uint32_t ActorActionBody::GetWallGroups(void) const noexcept
{
    return ToMask(CollisionGroup::Floor) | ToMask(CollisionGroup::Wall) | ToMask(CollisionGroup::CharacterWall);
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

/** @brief The sphere next to what it has touched, moved only over the ground: a wall does not lift. 0x1400E0DE0 (read). */
static bool PushOverGround(CVector& Center, const CollisionHit& Wall, float Distance) noexcept
{
    static constexpr float kNearlyLevel = 0.999f;

    const float Height = Center.m_Y - Wall.m_Point.m_Y;
    const float Squared = Distance * Distance - Height * Height;

    if (std::fabs(Wall.m_Normal.m_Y) > kNearlyLevel || Squared < 0.0f)
    {
        return false;
    }

    CVector Out = GetDirection(WithoutHeight(Center - Wall.m_Point));

    if (tp::K_MATH::DotProduct(Out, Wall.m_Normal) < 0.0f)
    {
        Out = Out * -1.0f;
    }

    Center = Out * std::sqrt(Squared) + Wall.m_Point + CVector{ 0.0f, Height, 0.0f };

    return true;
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
    const float Radius = m_pSpec->m_Radius;
    const CVector Waist = GetWaist();
    const bool WasInAir = IsInAir();
    CVector Next = m_Way + Waist;
    bool HasTouched = false;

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

        // In the air a wall takes the whole way over the ground, and only the way up or down is left.
        if (WasInAir && GetLength(Normal) > 0.0f && GetLength(Over) > 0.0f &&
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

    CollideWithFloor(Seconds);
    capgras::NotBuilt(0x14066B890, "water and chasms that end the game for the player");

    return HasTouched;
}

bool ActorActionBody::CollideWithFloor(float Seconds)
{
    static constexpr float kAbove = 0.8f;
    static constexpr float kDepth = 2.5f;
    static constexpr float kTolerance = 0.05f;
    static constexpr float kToleranceDown = 0.25f; // on the way down a slope
    static constexpr float kNoFloorDistance = 3.5f;
    static constexpr float kStuckTime = 5.0f;     // seconds just above a floor
    static constexpr float kLostTime = 7.0f;      // or above none, without moving
    static constexpr float kLongLostTime = 14.0f; // or even while moving
    static constexpr float kStandsStill = 0.1f;   // metres a frame
    static constexpr float kFalls = 0.001f;
    static constexpr int32_t kAnyFloor = 0xFF;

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
        const float Tolerance = (!IsInAir() && m_RiseSpeed < 0.0f ? kToleranceDown : kTolerance) * (Seconds * kFramesPerSecond);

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
            capgras::NotBuilt(0x14066D9D7, "a fall that is too deep to live");
        }
    }

    m_bHasLanded = AirTimeBefore > 0.0f && m_AirTime <= 0.0f;

    return HasFloor;
}

void ActorActionBody::UpdateModel(float Seconds)
{
    if (m_pSpec != nullptr)
    {
        capgras::NotBuilt(0x140671680, "other actors in the player's way");
        CollideWithWalls(Seconds);

        if (m_TurnStep != 0.0f)
        {
            const CVector Place = GetPosition();
            m_Matrix = tp::K_MATH::MakeRotationY(m_TurnStep) * m_Matrix;
            m_Matrix.SetColumn(tp::K_MATH::kTranslationColumn, Place);
        }

        capgras::NotBuilt(0x1406735C0, "leaning into a turn");
    }

    ApplyWay();
    ActorActionModel::UpdateModel(Seconds);
}

} // namespace snow
