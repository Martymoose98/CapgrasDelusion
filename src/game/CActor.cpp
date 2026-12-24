#include "game/CActor.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "capgras/Log.h"
#include "game/DamageInfo.h"
#include "game/PlayableManager.h"
#include "game/TaskSound.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr CVector kNowhere = {};
static constexpr float kGap = 0.01f; // metres between an actor and what it has touched: 0x140D4F030

static bool IsZero(const CVector& Vector) noexcept { return Vector.m_X == 0.0f && Vector.m_Y == 0.0f && Vector.m_Z == 0.0f; }

/** @brief The number that a level gives to water and to falls: not 0, which is none, nor the last one. */
static bool IsDeadly(const CollisionHit& Hit) noexcept
{
    static constexpr int32_t kNone = 0xFF;

    return Hit.m_bHit && Hit.m_Number != 0 && Hit.m_Number != kNone;
}

CActor::HandleMan& CActor::GetHandles(void)
{
    static HandleMan s_Handles;

    return s_Handles;
}

CActor::CActor(void) : m_Handle(GetHandles().Allocate(*this)) {}

CActor::~CActor(void) { GetHandles().Release(m_Handle); }

bool CActor::Execute(float Seconds)
{
    ExecuteFirst(Seconds);

    return ExecuteSecond(Seconds) && ExecuteThird(Seconds) && ExecuteFourth(Seconds);
}

/** @brief Not built: the two lists of values on their way somewhere, at +0x1F8 and +0x210. */
void CActor::ExecuteFirst(float Seconds)
{
    m_FrameSeconds = Seconds;
    m_UnhittableTime = std::max(0.0f, m_UnhittableTime - Seconds);
    m_Way = kNowhere;
    m_bHasWay = false;

    if (!IsZero(m_NextWay))
    {
        SetWay(m_NextWay);
        m_NextWay = kNowhere;
    }
}

CVector CActor::GetWaist(void) const noexcept { return tp::K_MATH::Transform(m_Matrix, m_WaistOffset); }

CMatrix CActor::GetWaistMatrix(void) const noexcept
{
    CMatrix Place = m_Matrix;
    Place.SetColumn(tp::K_MATH::kTranslationColumn, tp::K_MATH::Transform(m_Matrix, m_WaistOffset));

    return Place;
}

bool CActor::IsTouching(const CVector& Center, float Radius) const noexcept
{
    const float Own = GetRadius();
    const float Distance = Own + Radius;
    const CVector Between = GetWaist() - Center;

    return Own > 0.0f && Distance * Distance >= tp::K_MATH::DotProduct(Between, Between);
}

bool CActor::PushOut(CVector& Center, float Radius, bool OverGround) const noexcept
{
    const float Distance = GetRadius() + Radius;
    const CVector Waist = GetWaist();

    if (!KeepsOthersOut() || tp::K_MATH::GetLength(Center - Waist) > Distance)
    {
        return false;
    }

    // Over the ground it moves on its own height, on the circle that the sphere has there. 0x1400E0F30 (read).
    const CVector Middle = OverGround ? CVector{ Waist.m_X, Center.m_Y, Waist.m_Z } : Waist;
    const float Height = Waist.m_Y - Middle.m_Y;
    const float Squared = (Distance + kGap) * (Distance + kGap) - Height * Height;

    if (Squared >= 0.0f)
    {
        Center = Middle + tp::K_MATH::GetDirection(Center - Middle) * std::sqrt(Squared);
    }

    return true;
}

CVector CActor::GetMarkerPlace(void) const noexcept
{
    static constexpr float kOver = 1.0f; // 0x140D4F090

    return GetWaist() + CVector{ 0.0f, GetRadius() + kOver, 0.0f };
}

CVector CActor::GetLookPlace(void) const noexcept
{
    static constexpr float kHeight = 1.5f; // 0x140AD7900: of the waist's

    return GetPosition() + m_WaistOffset * kHeight;
}

CMatrix CActor::GetSightPlace(void) const noexcept
{
    CMatrix Place = GetMatrix();
    Place.SetColumn(tp::K_MATH::kTranslationColumn, CActor::GetLookPlace());

    return Place;
}

CVector CActor::GetShin(void) const noexcept
{
    static constexpr CVector kShin = { 0.0f, 0.25f, 0.0f };

    return GetPosition() + kShin;
}

float CActor::GetDeadlyFall(void) const noexcept
{
    static constexpr float kDeadlyFall = 20.0f;

    return kDeadlyFall;
}

bool CActor::LooksForWalls(uint32_t Frame) const noexcept
{
    static constexpr uint32_t kEveryEighth = 7;

    return m_WallFrames > 0 || ((Frame ^ m_Number) & kEveryEighth) == 0;
}

/** @brief Not built: a switch of the game's (0x14435AECD) that keeps all hits from enemies. */
bool CActor::IsNewHit(const DamageInfo& Hit) const noexcept
{
    static constexpr uint32_t kWindow = 0xFFFF;

    const uint32_t Last = m_LastBlows[static_cast<size_t>(Hit.m_Kind)];

    // An older blow than the last one counts only once the numbers have started again.
    if (Hit.m_Blow <= Last && Last - Hit.m_Blow < kWindow)
    {
        return false;
    }

    return Hit.Has(DamageFlag_Unknown1000000 | DamageFlag_HitsAlways) || m_UnhittableTime <= 0.0f;
}

bool CActor::MeetHit(DamageInfo& Hit, DamageResult& Result, int32_t Ball)
{
    if (!IsNewHit(Hit))
    {
        return false;
    }

    m_LastBlows[static_cast<size_t>(Hit.m_Kind)] = Hit.m_Blow;

    if (const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
    {
        Hit.m_pRates = pPlayer->GetHitRates(*this, Hit);
    }

    return TakeHit(Hit, Result, Ball);
}

void CActor::OnDeadlyGround(const CollisionHit& /*Ground*/)
{
    capgras::NotBuilt(0x1400E36B0, "the splash of whoever falls into water");
    OnDeadlyFall();
}

bool CActor::PushOverGround(CVector& Center, const CollisionHit& Wall, float Distance) noexcept
{
    static constexpr float kNearlyLevel = 0.999f;

    const float Height = Center.m_Y - Wall.m_Point.m_Y;
    const float Squared = Distance * Distance - Height * Height;

    if (std::fabs(Wall.m_Normal.m_Y) > kNearlyLevel || Squared < 0.0f)
    {
        return false;
    }

    const CVector From = Center - Wall.m_Point;
    CVector Out = tp::K_MATH::GetDirection({ From.m_X, 0.0f, From.m_Z });

    if (tp::K_MATH::DotProduct(Out, Wall.m_Normal) < 0.0f)
    {
        Out = Out * -1.0f;
    }

    Center = Out * std::sqrt(Squared) + Wall.m_Point + CVector{ 0.0f, Height, 0.0f };

    return true;
}

void CActor::Touch(const CollisionHit& Hit, Touched& Told)
{
    const bool IsFloor = Hit.m_Group == static_cast<int32_t>(CollisionGroup::Floor);
    bool& IsTold = IsFloor ? Told.m_bFloor : Told.m_bWall;

    if (IsTold || (!IsFloor && PassesWalls()))
    {
        return;
    }

    IsTold = true;

    if (IsFloor)
    {
        OnLanding(Hit);
    }
    else
    {
        OnWall(Hit);
    }
}

/** @brief A ray from the waist, then one from the shin. How long the way is between the two. */
float CActor::StopAtLevel(Touched& Told)
{
    CollisionWorld& World = CollisionWorld::GetInstance();

    if (const float Length = tp::K_MATH::GetLength(m_Way); Length > 0.0f)
    {
        const CVector Direction = tp::K_MATH::GetDirection(m_Way);
        const CVector Waist = GetWaist();

        if (const CollisionHit Hit = World.CheckRay(Waist, Direction, Length, GetWallGroups()); Hit.m_bHit)
        {
            const bool IsFloor = Hit.m_Group == static_cast<int32_t>(CollisionGroup::Floor);
            CVector Next = Waist + m_Way;

            if (IsFloor)
            {
                Next = Hit.m_Point;
            }
            else if (!PassesWalls())
            {
                Next = Hit.m_Point - Direction * (GetRadius() + kGap);
            }

            Touch(Hit, Told);
            SetWay(Next - Waist);
        }
    }

    const float Length = tp::K_MATH::GetLength(m_Way);

    if (Length > 0.0f)
    {
        const CollisionHit Hit = World.CheckRay(GetShin(), tp::K_MATH::GetDirection(m_Way), Length, GetWallGroups());

        if (Hit.m_bHit)
        {
            m_bHasWay = m_Way.m_Y < 0.0f || IsClimbing_maybe() || IsFlying_maybe();
            m_Way = m_bHasWay ? CVector{ 0.0f, m_Way.m_Y, 0.0f } : kNowhere;
            Touch(Hit, Told);
        }
    }

    return Length;
}

/** @brief Out of the walls round it, twice at most, sideways only. How long the way is then. */
float CActor::LeaveWalls(Touched& Told, float Length)
{
    static constexpr int32_t kPushes = 2;

    CollisionWorld& World = CollisionWorld::GetInstance();
    const float Radius = GetRadius();
    const CVector Waist = GetWaist();
    CVector Next = Waist + m_Way;
    bool IsAtWall = false;
    m_WallFrames = std::max(m_WallFrames - 1, 0);

    for (int32_t Push = 0; Push < kPushes; ++Push)
    {
        const CollisionHit Hit = World.CheckSphere(Next, Radius, GetCeilingGroups());

        if (!Hit.m_bHit)
        {
            break;
        }

        if (!PushOverGround(Next, Hit, Radius + kGap))
        {
            Next = Waist;
        }

        SetWay(Next - Waist);

        if (!Told.m_bWall)
        {
            Told.m_bWall = true;
            OnWall(Hit);
        }

        IsAtWall = true;
        m_WallFrames = kFramesAtWall;
    }

    if (!IsAtWall)
    {
        return Length;
    }

    // Not through the next wall.
    const float Pushed = tp::K_MATH::GetLength(m_Way);
    const CVector Direction = Pushed > 0.0f ? tp::K_MATH::GetDirection(m_Way) : kNowhere;

    if (const CollisionHit Hit = World.CheckRay(GetShin(), Direction, Pushed, GetCeilingGroups()); Hit.m_bHit)
    {
        m_Way = kNowhere;
        m_bHasWay = false;

        if (!Told.m_bWall)
        {
            Told.m_bWall = true;
            OnWall(Hit);
        }
    }

    return Pushed;
}

void CActor::FindFloor(Touched& Told, float Seconds)
{
    static constexpr float kOverWaist = 0.1f;
    static constexpr float kLeastAbove = 0.4f;
    static constexpr float kDepth = 2.5f;
    static constexpr float kDepthOfPeople = 1.0f;
    static constexpr float kNoFloor = 10.0f;     // on top of the depth
    static constexpr float kSnap = 0.05f;        // metres in a sixtieth of a second
    static constexpr float kSnapToFloor = 0.25f; // for who is kept on it
    static constexpr float kFramesPerSecond = 60.0f;
    static constexpr float kRises = 0.05f; // metres a second
    static constexpr float kGoesUp = 1e-5f;
    static constexpr float kHeldDown = -0.0156000005f; // 0x140AD78C0, not the nearest number to -0.0156
    static constexpr float kLeastFall = 0.001f;
    static constexpr float kFallsForever = 2.0f; // times the deadly fall, without a floor in sight

    const CVector From = GetPosition();
    const CVector To = From + m_Way;
    const float WayUp = m_Way.m_Y;
    const float OverFeet = std::max(m_WaistOffset.m_Y + GetRadius() + kOverWaist, kLeastAbove);
    const float Above = std::max(From.m_Y - To.m_Y + OverFeet, OverFeet);
    const float Depth = (GetKind() & Kind_Person) != 0 ? kDepthOfPeople : kDepth;
    const CollisionHit Below = CollisionWorld::GetInstance().CheckFloor(To, Above, Above + Depth);

    if (!Below.m_bHit)
    {
        m_FloorDistance = Depth + kNoFloor;

        if (-WayUp <= kLeastFall || !IsFalling_maybe())
        {
            m_FallenWay = 0.0f;

            return;
        }

        m_FallenWay -= WayUp;

        if (IsAlive() && m_FallenWay > GetDeadlyFall() * kFallsForever)
        {
            OnDeadlyFall();
        }

        return;
    }

    const float Rise = std::max(m_RiseSpeed, m_OtherRiseSpeed_maybe);
    float Snap = !IsInAir() && Rise <= kGap && KeepsToFloor() ? kSnapToFloor : kSnap;
    Snap *= Seconds * kFramesPerSecond;

    if (IsFlying_maybe() || (Rise > kRises && WayUp > 0.0f))
    {
        Snap = 0.0f;
    }

    m_FloorPoint = Below.m_Point;
    m_FloorNormal = Below.m_Normal;

    if (Below.m_Point.m_Y < To.m_Y - Snap)
    {
        m_FloorDistance = std::max(kGap, To.m_Y - Below.m_Point.m_Y);

        return;
    }

    SetWay(Below.m_Point - From);
    m_Floor = Below;

    if (WayUp <= kGoesUp && IsAlive() && m_FallenWay > GetDeadlyFall())
    {
        OnDeadlyFall();
    }

    if (m_FloorDistance != 0.0f || LandsAlways())
    {
        OnLanding(Below);
        m_FloorDistance = 0.0f;
    }

    if (Find({ Below.m_Owner.m_Index, Below.m_Owner.m_Serial }) == nullptr && IsDeadly(Below) && IsAlive())
    {
        OnDeadlyGround(Below);
    }

    m_RiseSpeed = std::max(m_RiseSpeed, kHeldDown);
    Told.m_bFloor = true;
    m_FallenWay = 0.0f;
}

/** @brief Water, and falls that kill: on the way, or for who is in the air just above. */
void CActor::FindDeadlyGround(void)
{
    static constexpr CVector kOver = { 0.0f, 1.0f, 0.0f };

    if ((GetKind() & Kind_Person) != 0 || !IsAlive())
    {
        return;
    }

    CollisionWorld& World = CollisionWorld::GetInstance();
    const uint32_t Trigger = ToMask(CollisionGroup::Trigger);
    const CVector From = GetPosition();
    const CVector To = From + m_Way;
    CollisionHit Hit = World.CheckLine(From, To, Trigger);

    if (!IsDeadly(Hit) && IsInAir())
    {
        Hit = World.CheckLine(To + kOver, To, Trigger);
    }

    if (IsDeadly(Hit))
    {
        OnDeadlyGround(Hit);
    }
}

bool CActor::CollideWithLevel(float Seconds, uint32_t Frame)
{
    static constexpr float kPartOfRadius = 0.5f;

    if (!m_bHasWay || !CollidesWithLevel())
    {
        return false;
    }

    Touched Told;
    float Length = StopAtLevel(Told);

    if (!PassesWalls() && GetRadius() > 0.0f && (LooksForWalls(Frame) || Told.m_bWall || Told.m_bFloor))
    {
        Length = LeaveWalls(Told, Length);
    }

    if (Length > GetRadius() * kPartOfRadius)
    {
        const float Left = tp::K_MATH::GetLength(m_Way);
        const CVector Direction = Left > 0.0f ? tp::K_MATH::GetDirection(m_Way) : kNowhere;
        const CVector Shin = GetShin();
        const CollisionHit Hit = CollisionWorld::GetInstance().CheckRay(Shin, Direction, Left, GetWallGroups());

        if (Hit.m_bHit)
        {
            SetWay(Hit.m_Point - Direction * kGap - Shin);
            const bool IsFloor = Hit.m_Group == static_cast<int32_t>(CollisionGroup::Floor);

            if (IsFloor && !Told.m_bFloor)
            {
                Told.m_bFloor = true;
                OnLanding(Hit);
            }
            else if (!IsFloor && !Told.m_bWall)
            {
                Told.m_bWall = true;
                OnWall(Hit);
            }
        }
    }

    FindFloor(Told, Seconds);
    FindDeadlyGround();

    return Told.m_bWall || Told.m_bFloor;
}

void CActor::SetWay(const CVector& Way) noexcept
{
    m_Way = Way;
    m_bHasWay = true;
}

/** @brief Not built: slot 21, which holds some classes back. Retail also finds the actor's new place in the grid of actors. */
void CActor::ApplyWay(void) noexcept
{
    if (m_bHasWay)
    {
        m_Matrix.SetColumn(tp::K_MATH::kTranslationColumn, GetPosition() + m_Way);
    }

    m_LastWay = m_bHasWay ? m_Way : kNowhere;
    m_Way = m_bHasWay ? kNowhere : m_Way;
    m_bHasWay = false;

    RememberMatrix();
}

void CActor::RememberMatrix(void) noexcept
{
    m_LastMatrices[m_NextMatrix] = m_Matrix;
    m_NextMatrix = (m_NextMatrix + 1) % m_LastMatrices.size();
}

void CActor::SetMatrix(const CMatrix& Matrix) noexcept
{
    m_bHasWay = true;
    m_Matrix = Matrix;
}

void CActor::SetPosition(const CVector& Position) noexcept
{
    m_bHasWay = true;
    m_Matrix.SetColumn(tp::K_MATH::kTranslationColumn, Position);
}

void CActor::PlaceAt(const CMatrix& Matrix, bool OnFloor)
{
    static constexpr float kDepth = 500.0f;
    static constexpr float kAbove = 0.05f;

    m_Floor.m_bHit = false;
    m_Floor.m_Owner.m_Serial = 0;
    m_Floor.m_Instance = 0;
    m_Floor.m_Face = -1;

    SetMatrix(Matrix);

    if (OnFloor)
    {
        PutOnFloor(kDepth, false, kAbove);
    }
    else if (const CollisionHit Below = CollisionWorld::GetInstance().CheckFloor(GetPosition(), kAbove, kDepth); Below.m_bHit)
    {
        m_FloorPoint = Below.m_Point;
        m_FloorNormal = Below.m_Normal;
        const CVector Way = Below.m_Point - GetPosition();
        m_FloorDistance = sqrtf(Way.m_X * Way.m_X + Way.m_Y * Way.m_Y + Way.m_Z * Way.m_Z);
    }

    m_LastMatrices.fill(m_Matrix);
    m_NextMatrix = 0;
}

bool CActor::PutOnFloor(float Depth, bool Always, float Above)
{
    const bool WasInAir = IsInAir();
    const CollisionHit Below = CollisionWorld::GetInstance().CheckFloor(GetPosition(), Above, Depth);

    if (Below.m_bHit)
    {
        m_Floor = Below;
    }
    else if (!Always || !m_Floor.m_bHit)
    {
        return false;
    }

    SetPosition(m_Floor.m_Point);
    m_FloorPoint = m_Floor.m_Point;
    m_FloorNormal = m_Floor.m_Normal;
    m_FloorDistance = 0.0f;

    if (WasInAir)
    {
        OnLanding(m_Floor);
    }

    return true;
}

uint32_t CActor::GetWallGroups(void) const noexcept
{
    return ToMask(CollisionGroup::Floor) | ToMask(CollisionGroup::Wall) | ToMask(CollisionGroup::CharacterWall) |
           ToMask(CollisionGroup::ComputerWall);
}

uint32_t CActor::GetCeilingGroups(void) const noexcept
{
    return ToMask(CollisionGroup::Wall) | ToMask(CollisionGroup::CharacterWall) | ToMask(CollisionGroup::ComputerWall);
}

void CActor::ResetStatus(void) noexcept
{
    m_WallFrames = 0;
    m_Floor = {};
}

int32_t CActor::HandleScriptMessage(int32_t Number, int32_t Value)
{
    static constexpr int32_t kIsInWay = 208;

    if (Number == kIsInWay)
    {
        SetInWay(Value != 0);

        return 0;
    }

    capgras::NotBuilt(0x1400E23B0 + static_cast<uint64_t>(Number),
                      ("what a script tells an actor: message " + std::to_string(Number)).c_str());

    return 0;
}

void CActor::Die(void) noexcept
{
    static constexpr int32_t kDeadFrames = 5;

    m_DeadFrames = kDeadFrames;
}

// ---- What is heard of it ---------------------------------------------------------------------------------------------------------

SoundHandle CActor::PlaySe(const char* Name, float Volume, float Seconds)
{
    if (!TaskSound::GetInstance().IsRunning())
    {
        return {};
    }

    if (!m_pSound)
    {
        m_pSound = std::make_unique<tp::sound::GameObject>("ActorSoundObject");
        m_SoundSwitches.GiveTo(*m_pSound);
        UpdateSound();
    }

    return CAudioMan::GetInstance().PlaySe(Name, *m_pSound, Volume, Seconds);
}

void CActor::SetSoundSwitch(const char* Group, const char* Value)
{
    if (Group == nullptr || Value == nullptr || *Group == '\0' || *Value == '\0')
    {
        return;
    }

    m_SoundSwitches.Set(Group, Value);

    if (m_pSound)
    {
        m_pSound->SetSwitch(Group, Value);
    }
}

void CActor::UpdateSound(void)
{
    static constexpr int kUpColumn = 1;
    static constexpr int kFrontColumn = 2;

    if (m_pSound)
    {
        m_pSound->SetPosition(GetPosition(), m_Matrix.GetColumn(kFrontColumn), m_Matrix.GetColumn(kUpColumn));
    }
}
