#include "game/CActorPartner.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
#include <utility>

#include "capgras/Log.h"
#include "game/ActorMan.h"
#include "game/CActorDoor.h"
#include "game/CEventMan.h"
#include "game/CGameTask.h"
#include "game/CScriptMan.h"
#include "game/CollisionWorld.h"
#include "game/GameRandom.h"
#include "game/PlayableManager.h"
#include "game/ScriptCallbacks.h"
#include "libtp/math/VectorMath.h"

using snow::ScriptAction;
using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;
using tp::mot::MotionPackages;

static constexpr float kPi = std::numbers::pi_v<float>;
static constexpr float kFramesPerSecond = 60.0f;
static constexpr float kUsualBlend = 0.2f; // 0x140ABEBE4
static constexpr CVector kNothing = {};
static constexpr float kWeight = 20.0f; // against others in the way: 0x14016F14E
static constexpr float kImmovable = 99999.0f;
static constexpr float kClockEnd = 43200.0f; // sixtieths of a second: twelve minutes, a multiple of all that is counted

static CVector GetForward(const CMatrix& Matrix) noexcept { return Matrix.GetColumn(tp::K_MATH::kForwardColumn); }
static CVector OnGround(const CVector& Way) noexcept { return { Way.m_X, 0.0f, Way.m_Z }; }
static float GetYawOf(const CVector& Direction) noexcept { return atan2f(Direction.m_X, Direction.m_Z); }
static CVector GetDirectionOf(float Yaw) noexcept { return { sinf(Yaw), 0.0f, cosf(Yaw) }; }
static float Wrap(float Angle) noexcept { return std::remainder(Angle, 2.0f * kPi); }

/** @brief Ground that is no actor's and no special one: 0, or 255 for what has none. */
static bool IsPlainFloor(const CollisionHit& Hit) noexcept
{
    static constexpr int32_t kNoNumber = 255;

    return Hit.m_bHit && (Hit.m_Number == 0 || Hit.m_Number == kNoNumber);
}

CActorPartner::CActorPartner(void) noexcept : CActorBodyBase(kChannels)
{
    static constexpr float kWaistOverRadius = 0.7f; // 0x14013E98C

    // 0x14013E9BD (read).
    m_Yaw.m_Rate = 0.09f;
    m_Yaw.m_MinStep = 0.001f;
    m_Yaw.m_MaxStep = 0.24f;

    // 0x14016F630 (read), from 0x14110DA74.
    static constexpr float kRadiansPerDegree = kPi / 180.0f;
    m_HeadLook.SetLimits({ .m_Yaw = 36.0f * kRadiansPerDegree,
                           .m_Pitch = 21.6f * kRadiansPerDegree,
                           .m_YawReach = 90.0f * kRadiansPerDegree,
                           .m_PitchReach = 63.0f * kRadiansPerDegree });

    SetKind(Kind_Companion);
    m_Radius = kRadius;
    m_WaistOffset = { 0.0f, kRadius + kWaistOverRadius, 0.0f };
}

const snow::ActorPlayable* CActorPartner::GetPlayer(void) const noexcept { return static_cast<const snow::ActorPlayable*>(Find(m_Player)); }

void CActorPartner::Accompany(const CActor& Player) noexcept
{
    m_Player = Player.GetHandle();
    m_Trail.Begin(Player.GetWaist());
}

bool CActorPartner::s_bHeedsComputerWalls = false;

uint32_t CActorPartner::GetWallGroups(void) const noexcept { return ToMask(CollisionGroup::Floor) | GetCeilingGroups(); }

uint32_t CActorPartner::GetCeilingGroups(void) const noexcept
{
    return ToMask(CollisionGroup::Wall) | ToMask(CollisionGroup::CharacterWall) |
           (s_bHeedsComputerWalls ? ToMask(CollisionGroup::ComputerWall) : 0);
}

void CActorPartner::SetMatrix(const CMatrix& Matrix) noexcept
{
    m_Yaw.m_Value = m_Yaw.m_Goal = GetYawOf(GetForward(Matrix));
    CActorBodyBase::SetMatrix(Matrix);
}

void CActorPartner::PlaceAt(const CMatrix& Matrix, bool OnFloor)
{
    m_OwnPlaces.Clear();
    CActorBodyBase::PlaceAt(Matrix, OnFloor);
}

void CActorPartner::SetMoveArea(int32_t Area) noexcept { m_Area = Area < 0 ? kNoArea : Area; }

bool CActorPartner::IsPlayerInArea(void) const
{
    const CActor* const pPlayer = Find(m_Player);

    return m_Area == kNoArea ||
           (pPlayer != nullptr && ScriptCallbacks::GetInstance().IsInArea(m_Area, pPlayer->GetPosition(), pPlayer->GetPosition()));
}

bool CActorPartner::Happens(float Seconds) const noexcept
{
    static constexpr float kAll = 100.0f;

    const float Frames = m_FrameSeconds * kFramesPerSecond;
    const int32_t Chances = Frames > 0.0f ? static_cast<int32_t>(Seconds * kFramesPerSecond / Frames) : 0;

    return Chances > 0 && kAll / static_cast<float>(Chances) >= GameRandom::GetFloat(0.0f, kAll);
}

bool CActorPartner::IsTurn(int32_t Sixtieths, uint32_t Shift) const noexcept
{
    const float Every = static_cast<float>(Sixtieths);
    const float Now = m_Sixtieths + static_cast<float>(Shift % static_cast<uint32_t>(Sixtieths));

    return std::floor(Now / Every) != std::floor((Now - m_FrameSeconds * kFramesPerSecond) / Every);
}

/** @brief From waist to waist, without what both have round them. 0x1400DC000 (read). */
float CActorPartner::GetDistanceTo(const CActor& Other) const noexcept
{
    return tp::K_MATH::GetLength(Other.GetWaist() - GetWaist()) - GetRadius() - Other.GetRadius();
}

bool CActorPartner::IsBetween(const CVector& From, const CVector& To) const
{
    return CollisionWorld::GetInstance().CheckLine(From, To, GetWallGroups()).m_bHit;
}

bool CActorPartner::IsWayToPlayerFree(void) const
{
    const CActor* const pPlayer = Find(m_Player);

    return pPlayer != nullptr && !IsBetween(GetWaist(), pPlayer->GetWaist());
}

// ---- motions --------------------------------------------------------------------------------------------------------------------------

bool CActorPartner::HasMotionEnded(void) const noexcept
{
    const auto* const pChannel = GetMotion().GetChannel(0);

    return pChannel == nullptr || pChannel->GetCurrent() == nullptr || pChannel->HasEnded();
}

bool CActorPartner::IsMotionFree(void) const noexcept { return !m_Next && (m_bLoops || HasMotionEnded()); }

/** @brief 0x1401592F0 (read). */
void CActorPartner::Play(int32_t Motion, bool Loops, float BlendSeconds, float Speed, float Frame)
{
    m_Next.reset();
    m_bLoops = Loops;

    if (Motion == MotionPackages::kNoMotion || !GetMotion().IsCreated())
    {
        return;
    }

    tp::mot::MotionOrder Order;
    Order.m_Motion = Motion;
    Order.m_bLoops = Loops;
    Order.m_BlendTime = BlendSeconds;
    Order.m_Start = tp::mot::MotionOrder::Start::GoOn;
    Order.m_Speed = Speed;
    Order.m_Frame = Frame;
    CActorBodyBase::Play(0, Order);
}

void CActorPartner::Play(Move Which, bool Loops, float BlendSeconds)
{
    Play(GetMotion().IsCreated() ? GetMotion().Find(GetMotionName(Which)) : MotionPackages::kNoMotion, Loops, BlendSeconds);
    m_Move = Which;
}

// ---- a talk ---------------------------------------------------------------------------------------------------------------------------

void CActorPartner::PlayNamed(const char* Name, float BlendSeconds)
{
    const int32_t Motion = Name != nullptr && GetMotion().IsCreated() ? GetMotion().Find(Name) : MotionPackages::kNoMotion;

    if (Motion != MotionPackages::kNoMotion)
    {
        Play(Motion, true, BlendSeconds);
    }
}

void CActorPartner::StandAfterTalk(void)
{
    static constexpr float kBlendSeconds = 0.5f; // 0x140D4F070

    if (!m_bKeepsMotionInTalks && !IsTalkingStill())
    {
        PlayNamed(GetMotionAfterTalk(), kBlendSeconds);
    }

    GetMotion().StopUpperChannels();
}

void CActorPartner::MoveLips(void)
{
    static constexpr int32_t kFaceChannel = 1;
    static constexpr float kBlendSeconds = 0.2f; // 0x140ABEBE4

    const int32_t Lips = GetMotion().IsCreated() ? GetMotion().Find("_facial_lip_ad") : MotionPackages::kNoMotion;

    if (Lips != MotionPackages::kNoMotion)
    {
        tp::mot::MotionOrder Order;
        Order.m_Motion = Lips;
        Order.m_bLoops = true;
        Order.m_BlendTime = kBlendSeconds;
        Order.m_Start = tp::mot::MotionOrder::Start::GoOn;
        CActorBodyBase::Play(kFaceChannel, Order);
    }
}

int32_t CActorPartner::HandleMessage(const ActorMessage& Message)
{
    static constexpr float kGestureBlendSeconds = 0.2f; // 0x140ABEBE4

    switch (Message.m_Number)
    {
    case ActorMessage::kTalksWith:
        m_TalkPartner = Message.m_pFrom != nullptr ? Message.m_pFrom->GetHandle() : CActor::Handle();

        if (Message.m_Value == 0)
        {
            if (!m_bKeepsMotionInTalks && !IsTalkingStill())
            {
                PlayNamed(GetTalkMotion(), kGestureBlendSeconds);
            }

            MoveLips();
        }

        break;

    case ActorMessage::kTalkEnds:
    case ActorMessage::kTalkIsOver:
        StandAfterTalk();
        m_TalkPartner = {};
        break;

    case ActorMessage::kVoiceEnds:
        StandAfterTalk();
        break;

    default:
        break;
    }

    return CActorBodyBase::HandleMessage(Message);
}

/** @brief 0x140143480 (read). */
void CActorPartner::GoWith(Move Which)
{
    if (IsMotionFree() && m_Move != Which)
    {
        Play(Which, true, kUsualBlend);
    }
}

/** @brief 0x1401548E0 (read). */
CVector CActorPartner::GetMotionWay(void) const noexcept
{
    return GetMotion().IsCreated() ? GetMotion().GetRootStep(0).GetColumn(tp::K_MATH::kTranslationColumn) : kNothing;
}

/** @brief 0x140154910 (read), of which only the turn counts. */
float CActorPartner::GetMotionTurn(void) const noexcept
{
    return GetMotion().IsCreated() ? GetYawOf(GetForward(GetMotion().GetRootStep(0))) : 0.0f;
}

/**
 * @brief DELIBERATE DEVIATION: while a script holds the actors, as for a talk, only their decisions stop (0x14014B490, 0x14014D890),
 * and the motions go on (0x14014BD90; all read). Nothing was found in retail that has a companion stand first, so that one who is on
 * the way would walk on the spot for as long as the talk is open. Ours stands, and then goes on as before.
 */
void CActorPartner::StandWhileHeld(void)
{
    const bool IsHeld = (CScriptMan::GetInstance().GetPause() & CScriptMan::Pause_Actors) != 0;

    if (IsHeld && (m_Move == Move::Walk || m_Move == Move::Dash))
    {
        m_HeldMove = m_Move;
        Play(Move::Stand, true, kUsualBlend);
    }
    else if (!IsHeld && m_HeldMove)
    {
        // Something else may have come meanwhile, as when they are put somewhere.
        if (m_Move == Move::Stand && m_State != State::Stay)
        {
            Play(*m_HeldMove, true, kUsualBlend);
        }

        m_HeldMove.reset();
    }
}

/** @brief In 0x140157350 (read): the motion that waits for the end of the one before. */
void CActorPartner::PrepareExecute(float Seconds)
{
    StandWhileHeld();
    CActorBodyBase::PrepareExecute(Seconds);

    if (m_Next && HasMotionEnded())
    {
        const NextMotion Now = *m_Next;
        Play(Now.m_Which, Now.m_bLoops, Now.m_BlendSeconds);
    }
}

/** @brief 0x140143770 (read): who dashes and has to turn round does so with a motion, and slides on a little. */
void CActorPartner::TurnTowards(const CVector& Direction)
{
    static constexpr float kSlide = 0.08f; // metres in the next frame, 0x140AEA040

    if (m_Move == Move::Turn)
    {
        return;
    }

    const CVector Forward = GetForward(GetMatrix());

    if (m_Move == Move::Dash && tp::K_MATH::Dot(Forward, Direction) < 0.0f)
    {
        m_Yaw.m_Goal = m_Yaw.m_Value;
        Play(Move::Turn, false, kUsualBlend);
        SetNextWay(Forward * kSlide);
        return;
    }

    m_Yaw.m_Goal = GetYawOf(Direction);
}

// ---- what they do ---------------------------------------------------------------------------------------------------------------------

void CActorPartner::Change(State New)
{
    if (m_State != New)
    {
        m_State = New;
        m_StateTime = 0.0f;
        Begin(New);
    }
}

/** @brief 304: 0x14013E4F0 (read), without the states of a fight. */
void CActorPartner::Begin(State New)
{
    static constexpr float kJump = 0.24f; // metres in a sixtieth of a second
    static constexpr float kShortBlend = 0.05f;
    static constexpr float kPause = 1.5f; // seconds of coming nearer without magic
    static constexpr float kPauseInFirstPart = 1.0f;

    switch (New)
    {
    case State::Follow:
        if (Find(m_Player) == nullptr || !IsPlayerInArea())
        {
            Change(State::Stay);
        }
        else
        {
            m_Trail.SetMode(WayTrail::Mode::ToTarget);
        }

        break;

    case State::Jump:
        Play(Move::JumpStart, false, kUsualBlend);
        PlayNext(Move::JumpFirst, false, kShortBlend);
        m_JumpFrom = GetPosition();
        m_RiseSpeed = kJump;
        m_bFliesThere = true;
        break;

    case State::Roll:
        Play(Move::Roll, false, kUsualBlend);
        break;

    case State::Approach:
        m_ApproachPause = IsInFirstPart() ? kPauseInFirstPart : kPause;
        break;

    case State::Watch:
        if (!IsInFirstPart())
        {
            Change(State::Stay);
        }

        break;

    default:
        break;
    }
}

/** @brief 329: 0x14016CC20 (read): when the player is too far away, or out of sight. */
bool CActorPartner::TryToFollow(void)
{
    static constexpr int32_t kFramesBetweenLooks = 16;

    const CActor* const pPlayer = Find(m_Player);

    if (pPlayer == nullptr)
    {
        return false;
    }

    if (tp::K_MATH::GetLength(OnGround(pPlayer->GetPosition() - GetPosition())) <= kFollowDistance &&
        (!IsTurn(kFramesBetweenLooks, GetNumber()) || IsWayToPlayerFree()))
    {
        return false;
    }

    Change(State::Follow);

    return true;
}

/** @brief 305: 0x14013B110 (read), as long as nobody is to be fought. */
void CActorPartner::Stay(void)
{
    static constexpr float kFirstSeconds = 0.6f;
    static constexpr float kStrollEvery = 7.0f;     // seconds, on the average
    static constexpr float kStrollAwayEvery = 4.0f; // once they have walked off
    static constexpr float kLeastHeight = 1.5f;     // metres
    static constexpr float kStrollLength = 7.0f;

    if (m_Move != Move::Stand && IsMotionFree())
    {
        Play(Move::Stand, true, kUsualBlend);
    }

    const CActor* const pPlayer = Find(m_Player);

    if (m_StateTime <= kFirstSeconds || pPlayer == nullptr)
    {
        return;
    }

    const bool IsInArea = IsPlayerInArea();

    if (IsInArea && m_bIsAway)
    {
        const CVector Way = pPlayer->GetPosition() - GetPosition();

        if (tp::K_MATH::GetLength(OnGround(Way)) > kFollowDistance && fabsf(Way.m_Y) < kLeastHeight)
        {
            if (IsWayToPlayerFree())
            {
                Change(State::Follow);
                m_bIsAway = false;
            }
        }
        else if (Happens(kStrollAwayEvery))
        {
            if (const std::optional<CVector> Free = FindFreeDirection(kStrollLength))
            {
                m_Yaw.m_Goal = GetYawOf(*Free);
                Change(State::Stroll);
            }
        }

        return;
    }

    if (!(IsInArea && TryToFollow()) && Happens(kStrollEvery))
    {
        Change(State::Stroll);
    }
}

/** @brief 0x140133990 (read): one of sixteen directions, taken by chance, in which there is no wall so soon. */
std::optional<CVector> CActorPartner::FindFreeDirection(float Length) const
{
    static constexpr size_t kDirections = 16;

    std::array<int32_t, kDirections> Order;

    for (size_t Index = 0; Index < kDirections; ++Index)
    {
        Order[Index] = static_cast<int32_t>(Index);
    }

    for (int32_t& Next : Order)
    {
        std::swap(Next, Order[static_cast<size_t>(GameRandom::Get()) % kDirections]);
    }

    for (const int32_t Next : Order)
    {
        const CVector Direction = GetDirectionOf(static_cast<float>(Next) * 2.0f * kPi / static_cast<float>(kDirections) - kPi);

        if (!CollisionWorld::GetInstance().CheckRay(GetWaist(), Direction, Length, GetWallGroups()).m_bHit)
        {
            return Direction;
        }
    }

    return std::nullopt;
}

/** @brief 321: 0x14013C230 (read). */
void CActorPartner::Stroll(void)
{
    static constexpr float kEndAfter = 1.2f; // seconds
    static constexpr float kEndEvery = 1.5f;
    static constexpr float kTurnAfter = 1.0f;
    static constexpr float kTurnEvery = 4.0f;
    static constexpr float kTurnLength = 7.0f;
    static constexpr float kFollowAfter = 3.0f;
    static constexpr float kLeastHeight = 5.5f; // metres
    static constexpr float kLookAhead = 1.1f;   // times the way of this frame, 0x140AEA070

    const snow::ActorPlayable* const pPlayer = GetPlayer();

    if ((pPlayer != nullptr && pPlayer->IsLedByScript()) || (m_StateTime > kEndAfter && Happens(kEndEvery)))
    {
        Change(State::Stay);
        return;
    }

    if (m_StateTime > kTurnAfter && Happens(kTurnEvery))
    {
        if (const std::optional<CVector> Free = FindFreeDirection(kTurnLength))
        {
            m_Yaw.m_Goal = GetYawOf(*Free);
        }
    }

    if (m_StateTime > kFollowAfter && pPlayer != nullptr && IsPlayerInArea())
    {
        const CVector Way = pPlayer->GetPosition() - GetPosition();

        if (fabsf(Way.m_Y) < kLeastHeight && tp::K_MATH::GetLength(OnGround(Way)) > kFollowDistance && IsWayToPlayerFree())
        {
            m_bIsAway = false;
            Change(State::Follow);
            return;
        }
    }

    GoWith(Move::Walk);

    if (const CVector Way = GetMotionWay(); MayGo(Way * kLookAhead))
    {
        AddWay(Way);
    }
}

/** @brief 0x140134190 (read): whether there is ground that way. If there is none they may jump down, once they look there. */
bool CActorPartner::MayGo(const CVector& Way)
{
    static constexpr float kAbove = 0.4f;
    static constexpr float kDepth = 12.0f;
    static constexpr float kStep = 2.3f;       // metres that they go down without more ado
    static constexpr float kDeepStep = 4.5f;   // and if they cannot jump
    static constexpr float kLooksThere = 0.1f; // radians

    const CollisionHit Floor = CollisionWorld::GetInstance().CheckFloor(GetPosition() + Way, kAbove, kDepth);
    const float Down = IsPlainFloor(Floor) ? GetPosition().m_Y + Way.m_Y - Floor.m_Point.m_Y : kDepth * kDepth;

    if (Floor.m_bHit && Down <= kStep)
    {
        return true;
    }

    if (fabsf(Wrap(m_Yaw.m_Goal - m_Yaw.m_Value)) > kLooksThere)
    {
        return false;
    }

    const JumpKind Kind = FindJump(m_JumpTo);
    m_JumpsLeft = static_cast<int32_t>(Kind);

    if (Kind != JumpKind::None)
    {
        Change(State::Jump);
        return true;
    }

    return (Floor.m_bHit && Down <= kDeepStep) || IsBetween(GetShin(), GetShin() + Way);
}

/** @brief 0x14013D140 (read): over what is in front of them, or down from an edge, to ground that is not too far below. */
CActorPartner::JumpKind CActorPartner::FindJump(CVector& Place) const
{
    static constexpr int32_t kHeights = 4;
    static constexpr float kHeight = 1.5f; // each, from their feet
    static constexpr float kRadiiAhead = 1.8f;
    static constexpr float kStartAhead = 2.0f;
    static constexpr float kStartAbove = 2.0f;
    static constexpr float kDepth = 9.0f;
    static constexpr float kAbove = 0.1f;
    static constexpr int32_t kPlaces = 4;
    static constexpr float kNextAhead = 1.5f;
    static constexpr float kOverThePlace = 0.2f;
    static constexpr float kOneJump = 2.5f;     // metres up
    static constexpr float kFarthestOne = 4.0f; // metres ahead

    if (m_JumpPause > 0.0f || !m_bMayJump)
    {
        return JumpKind::None;
    }

    CollisionWorld& World = CollisionWorld::GetInstance();
    const CVector Ahead = tp::K_MATH::Normalize(OnGround(GetForward(GetMatrix())));
    const CVector From = GetPosition();
    CVector Over = From;
    bool IsBlocked = true;

    for (int32_t Index = 0; Index < kHeights && IsBlocked; ++Index)
    {
        Over.m_Y += kHeight;
        IsBlocked = World.CheckRay(Over, Ahead, GetRadius() * kRadiiAhead, GetWallGroups()).m_bHit;
    }

    if (IsBlocked)
    {
        return JumpKind::None;
    }

    CVector Start = Over + CVector{ 0.0f, kStartAbove, 0.0f } + Ahead * kStartAhead;

    for (int32_t Index = 0; Index < kPlaces; ++Index)
    {
        if (const CollisionHit Floor = World.CheckFloor(Start, kAbove, kDepth); IsPlainFloor(Floor))
        {
            const float Rise = std::max(Over.m_Y - From.m_Y, Floor.m_Point.m_Y - From.m_Y) + kOverThePlace;
            const float Length = static_cast<float>(Index + 1) * kNextAhead;
            Place = Floor.m_Point;

            return Rise <= kOneJump && Length <= kFarthestOne ? JumpKind::Once : JumpKind::Twice;
        }

        Start = Start + Ahead * kNextAhead;
    }

    return JumpKind::None;
}

/** @brief 320: 0x140137F90 (read). */
void CActorPartner::Jump(float Seconds)
{
    static constexpr float kThere = 0.2f; // metres
    static constexpr float kAbove = 0.01f;
    static constexpr float kDepth = 4.0f;
    static constexpr float kNotFarBelow = 0.5f;
    static constexpr float kFastest = 24.0f / 3.6f; // metres a second
    static constexpr float kFallsBack = 7.0f;       // then they look for another place
    static constexpr float kLeastAway = 1.5f;
    static constexpr float kMostAway = 5.0f;
    static constexpr float kPlaceAbove = 2.4f;
    static constexpr int32_t kPlaces = 8;
    static constexpr int32_t kGiveUp = -2;
    static constexpr float kAgain = 0.24f; // metres in a sixtieth of a second
    static constexpr float kInNeed = 0.26f;
    static constexpr float kBlend = 0.05f;

    CollisionWorld& World = CollisionWorld::GetInstance();
    const CVector Way = OnGround(m_JumpTo - GetPosition());
    const float Length = tp::K_MATH::GetLength(Way);
    m_Yaw.m_Goal = Length > 0.0f ? GetYawOf(Way) : m_Yaw.m_Goal;

    if (m_bFliesThere && Length < kThere)
    {
        const CollisionHit Floor = World.CheckFloor(GetPosition(), kAbove, kDepth);
        m_bFliesThere = !Floor.m_bHit || Floor.m_Point.m_Y < m_JumpTo.m_Y - kNotFarBelow;
    }

    if (m_bFliesThere)
    {
        const float Speed = std::min(kFastest, kFastest * Length);
        AddWay(OnGround(GetForward(GetMatrix())) * std::min(Speed * Seconds, Length));
    }

    if (m_RiseSpeed >= 0.0f)
    {
        return;
    }

    // On the way down: another jump, or whatever helps.
    if (m_JumpsLeft <= 1 && (m_JumpTo.m_Y <= GetPosition().m_Y || World.CheckFloor(GetPosition(), kAbove, kDepth).m_bHit))
    {
        return;
    }

    const int32_t Left = m_JumpsLeft--;

    if (Left > 1)
    {
        m_RiseSpeed = kAgain;
    }
    else if (Left <= kGiveUp)
    {
        AppearNearPlayer();
        return;
    }
    else
    {
        m_JumpTo = m_FloorPoint;

        // 0x140143080 (read, but which of its numbers is what is inferred): round about them, if the last ground is too far away.
        for (int32_t Index = 0; Index < kPlaces && tp::K_MATH::GetLength(m_JumpTo - GetPosition()) >= kFallsBack; ++Index)
        {
            const CVector Direction = GetDirectionOf(static_cast<float>(Index) * 2.0f * kPi / static_cast<float>(kPlaces));

            if (const CollisionHit Floor = World.CheckFloor(GetPosition() + Direction * kPlaceAbove, kLeastAway, kMostAway);
                IsPlainFloor(Floor))
            {
                m_JumpTo = Floor.m_Point;
                break;
            }
        }

        m_RiseSpeed = kInNeed;
    }

    Play(Move::JumpAgain, false, kBlend);
    m_bFliesThere = true;
}

void CActorPartner::ApplyWay(void) noexcept
{
    static constexpr float kAbove = 0.5f;
    static constexpr float kOverPlayer = 2.0f;
    static constexpr float kLeastDepth = 5.0f; // metres
    static constexpr float kMostDepth = 15.0f;

    if (!IsLedByScript() && !CEventMan::GetInstance().IsRunning() && m_State != State::Jump && m_State != State::Roll)
    {
        CollisionWorld& World = CollisionWorld::GetInstance();
        const CActor* const pPlayer = Find(m_Player);
        const float Height = GetPosition().m_Y - (pPlayer != nullptr ? pPlayer->GetPosition().m_Y : GetPosition().m_Y);
        const float Depth = std::clamp(Height + kOverPlayer, kLeastDepth, kMostDepth);

        if (m_RiseSpeed <= 0.0f && !World.CheckFloor(GetPosition() + GetWay(), kAbove, Depth).m_bHit)
        {
            SetWay({ 0.0f, GetWay().m_Y, 0.0f });
        }

        if (!World.CheckFloor(GetPosition(), kAbove, kLeastDepth).m_bHit)
        {
            FindJump(m_JumpTo);
            m_JumpsLeft = static_cast<int32_t>(JumpKind::Twice);
            Change(State::Jump);
        }
    }

    CActorBodyBase::ApplyWay();
}

/** @brief 0x140144CF0 (read). @return whether there is ground, not too far away */
bool CActorPartner::RollTo(const CVector& Place)
{
    static constexpr float kDepth = 10.0f;
    static constexpr float kMostHeight = 3.5f; // metres
    static constexpr float kLeastLength = 0.1f;
    static constexpr float kMostLength = 15.0f;
    static constexpr float kUsualLength = 6.0f;
    static constexpr float kSlowest = 0.5f;
    static constexpr float kFastest = 1.3f;
    static constexpr float kSpeed = 80.0f / 3.6f / kFramesPerSecond;

    const CollisionHit Floor = CollisionWorld::GetInstance().CheckFloor(Place, 0.0f, kDepth);

    if (!IsPlainFloor(Floor))
    {
        return false;
    }

    const CVector Way = Floor.m_Point - GetPosition();
    const float Length = tp::K_MATH::GetLength(OnGround(Way));

    if (fabsf(Way.m_Y) > kMostHeight || Length < kLeastLength || Length > kMostLength)
    {
        return false;
    }

    m_JumpFrom = GetPosition();
    m_JumpTo = Floor.m_Point;
    m_RiseSpeed = 0.0f;
    m_RollSpeed = std::clamp(Length / kUsualLength, kSlowest, kFastest) * kSpeed;
    m_Yaw.m_Value = m_Yaw.m_Goal = GetYawOf(Way);
    Change(State::Roll);

    return true;
}

/** @brief A part of 0x14013F810 (read): when the player went where the wall is, and there is ground behind it. */
bool CActorPartner::RollPast(const CollisionHit& Wall)
{
    static constexpr float kEyesAbove = 4.0f;
    static constexpr float kThatWay = 0.5f;
    static constexpr float kFreeAhead = 10.0f; // metres
    static constexpr float kFirstAhead = 5.0f;
    static constexpr int32_t kPlaces = 5;
    static constexpr float kAbove = 1.0f;
    static constexpr float kDepth = 7.0f;

    const CActor* const pPlayer = Find(m_Player);

    if (pPlayer == nullptr)
    {
        return false;
    }

    CollisionWorld& World = CollisionWorld::GetInstance();
    const uint32_t AllWalls = GetWallGroups() | ToMask(CollisionGroup::ComputerWall);
    const CVector Waist = GetWaist();
    CVector Target = pPlayer->GetWaist();
    const WayTrail::Way Found =
        m_Trail.Find(Waist, kEyesAbove, Target, [this](const CVector& From, const CVector& To) { return IsBetween(From, To); });
    const CVector ToWall = tp::K_MATH::Normalize(Wall.m_Point - GetPosition());

    if (Found == WayTrail::Way::None || tp::K_MATH::Dot(tp::K_MATH::Normalize(Target - GetPosition()), ToWall) <= kThatWay)
    {
        return false;
    }

    if (!World.CheckLine(Waist, Target, AllWalls).m_bHit && RollTo(Target))
    {
        return true;
    }

    const CVector Ahead = GetForward(GetMatrix());

    if (World.CheckLine(Waist, Waist + Ahead * kFreeAhead, AllWalls).m_bHit)
    {
        return false;
    }

    // Retail looks for ground further and further ahead, but then always goes to where the wall was met.
    for (int32_t Index = 0; Index < kPlaces; ++Index)
    {
        const CVector Place = GetPosition() + Ahead * (kFirstAhead + static_cast<float>(Index));

        if (World.CheckFloor(Place, kAbove, kDepth).m_bHit && !World.CheckLine(Waist, Wall.m_Point, AllWalls).m_bHit &&
            RollTo(Wall.m_Point))
        {
            return true;
        }
    }

    return false;
}

/** @brief 366: 0x14013A750 (read): straight there, with nothing in the way. */
void CActorPartner::Roll(float Seconds)
{
    static constexpr float kThere = 0.1f;  // metres
    static constexpr float kSlide = 0.32f; // metres in the next frame, 0x140AEA060

    const CVector Way = m_JumpTo - GetPosition();
    const float Length = tp::K_MATH::GetLength(Way);
    m_RiseSpeed = 0.0f;

    if (Length < kThere)
    {
        SetPosition(m_JumpTo);
        SetNextWay(GetForward(GetMatrix()) * kSlide);
        Change(State::Follow);
        return;
    }

    m_Yaw.m_Value = m_Yaw.m_Goal = GetYawOf(Way);
    AddWay(tp::K_MATH::Normalize(Way) * std::min(Seconds * kFramesPerSecond * m_RollSpeed, Length));
}

/** @brief 319: 0x14013AA70 (read). */
void CActorPartner::Follow(void)
{
    static constexpr float kNearEnough = 0.4f; // times the distance
    static constexpr float kEyesAbove = 4.0f;
    static constexpr float kWithoutWay = 1.0f; // seconds
    static constexpr float kAhead = 20.0f;
    static constexpr float kStopsBefore = 2.0f;
    static constexpr float kIsNear = 3.0f;
    static constexpr float kAlongFor = 1.0f; // seconds
    static constexpr float kWalksOn = 1.0f;  // metres: who walks goes on walking, who dashes goes on dashing
    static constexpr float kDashesOn = -0.5f;
    static constexpr float kFullSpeedFrom = 6.0f;
    static constexpr float kSpeedPerMetre = 0.15f;
    static constexpr float kLeastSpeed = 0.7f;

    const CActor* const pPlayer = Find(m_Player);

    if (pPlayer == nullptr || GetDistanceTo(*pPlayer) < kFollowDistance * kNearEnough || !IsPlayerInArea())
    {
        Change(State::Stay);
        return;
    }

    const float Distance = GetDistanceTo(*pPlayer);
    const CVector Waist = GetWaist();
    CVector Target = pPlayer->GetWaist();
    const WayTrail::Way Found =
        m_Trail.Find(Waist, kEyesAbove, Target, [this](const CVector& From, const CVector& To) { return IsBetween(From, To); });

    if (Found != WayTrail::Way::None)
    {
        m_SecondsWithoutWay = 0.0f;
    }
    else
    {
        if (m_Trail.GetMode() == WayTrail::Mode::Along)
        {
            m_Trail.SetMode(WayTrail::Mode::ToTarget);
            Change(State::Stay);
            return;
        }

        m_SecondsWithoutWay += m_FrameSeconds;

        if (m_SecondsWithoutWay > kWithoutWay)
        {
            m_Trail.SetMode(WayTrail::Mode::Along);
        }

        Target = Waist + GetForward(GetMatrix()) * kAhead;
    }

    const CVector Direction = tp::K_MATH::Normalize(OnGround(Target - Waist));

    if (Found == WayTrail::Way::Straight)
    {
        if (Distance < kFollowDistance - kStopsBefore)
        {
            Change(State::Stay);
            return;
        }

        if (Distance < kFollowDistance + kIsNear)
        {
            m_OwnPlaces.Clear();
        }
    }

    if (m_Trail.GetMode() == WayTrail::Mode::Along && m_Trail.GetModeTime() > kAlongFor && Happens(kAlongFor))
    {
        m_Trail.SetMode(WayTrail::Mode::ToTarget);
    }

    const float More = m_Move == Move::Walk ? kWalksOn : m_Move == Move::Dash ? kDashesOn : 0.0f;
    GoWith(Distance >= kFollowDistance + More ? Move::Dash : Move::Walk);
    TurnTowards(Direction);

    // Retail slows them down four metres earlier while the camera is near (0x14013B006).
    const float Speed = std::clamp((Distance - kFullSpeedFrom) * kSpeedPerMetre, kLeastSpeed, 1.0f);
    AddWay(GetMotionWay() * Speed);
    m_Yaw.m_Goal = Wrap(m_Yaw.m_Goal + GetMotionTurn());
}

/** @brief Beside a wall that is to the right or to the left. */
static CVector GetWayAlong(const CVector& Normal, bool IsRight) noexcept
{
    return IsRight ? CVector{ -Normal.m_Z, 0.0f, Normal.m_X } : CVector{ Normal.m_Z, 0.0f, -Normal.m_X };
}

/** @brief 324: 0x14013BE60 (read): with a hand at the wall, until it ends; then after the trail. */
void CActorPartner::GoAlongWall(float Seconds)
{
    static constexpr float kReach = 2.0f;
    static constexpr float kLeastSeconds = 0.1f; // without a wall
    static constexpr float kMostSeconds = 0.3f;

    if (m_WallSeconds > 0.0f)
    {
        m_WallSeconds -= Seconds;

        if (m_WallSeconds <= 0.0f)
        {
            m_WallSeconds = -1.0f;
            Change(State::Follow);
            m_Trail.SetMode(WayTrail::Mode::Along);
            return;
        }
    }

    const CVector Ahead = GetDirectionOf(m_Yaw.m_Goal);
    const CVector Left = { Ahead.m_Z, 0.0f, -Ahead.m_X };
    const CollisionHit Wall =
        CollisionWorld::GetInstance().CheckRay(GetShin(), m_bWallIsRight ? Left * -1.0f : Left, kReach, GetWallGroups());

    if (Wall.m_bHit)
    {
        m_WallSeconds = -1.0f;

        if (tp::K_MATH::Dot(Ahead, Wall.m_Normal) < 0.0f)
        {
            m_Yaw.m_Goal = GetYawOf(GetWayAlong(Wall.m_Normal, m_bWallIsRight));
        }
    }
    else if (m_WallSeconds < 0.0f)
    {
        m_WallSeconds = GameRandom::GetFloat(kLeastSeconds, kMostSeconds);
    }

    AddWay(GetMotionWay());
}

/**
 * @brief The part of a way that goes along a wall: at least a tenth of the whole, and a little off the wall. Nothing for one that goes
 * straight against it. Twice in 0x140134940 (read).
 */
static CVector GetSlide(const CVector& Direction, float Length, float Whole, const CVector& Normal) noexcept
{
    static constexpr float kLeastShare = 0.1f;
    static constexpr float kOffWall = 0.01f; // metres

    const CVector Along = tp::K_MATH::Normalize(tp::K_MATH::Cross(tp::K_MATH::Cross(Normal, Direction), Normal));
    const float Share = tp::K_MATH::Dot(Along, Direction);

    return fabsf(Share) <= kLeastShare ? kNothing : OnGround(Along * std::max(Share * Length, Whole * kLeastShare) + Normal * kOffWall);
}

/** @brief The first part of 0x140134940 (read): two rays over their feet. */
void CActorPartner::SlideAlongWalls(Touched& Told)
{
    static constexpr int32_t kTimes = 2;

    const float Whole = tp::K_MATH::GetLength(m_WantedWay);

    for (int32_t Time = 0; Time < kTimes; ++Time)
    {
        const CVector Way = GetWay();
        const float Length = tp::K_MATH::GetLength(Way);
        const CVector Direction = tp::K_MATH::Normalize(Way);

        if (Length <= 0.0f)
        {
            break;
        }

        const CollisionHit Hit = CollisionWorld::GetInstance().CheckRay(GetShin(), Direction, Length, GetWallGroups());

        if (!Hit.m_bHit)
        {
            break;
        }

        const CVector Slide = GetSlide(Direction, Length, Whole, Hit.m_Normal);
        SetWay({ Slide.m_X, Way.m_Y, Slide.m_Z });

        if (!std::exchange(Told.m_bWall, true))
        {
            OnWall(Hit);
        }
    }
}

/** @brief The second part of 0x140134940 (read): the sphere round their waist, and that the way does not become longer by all this. */
void CActorPartner::KeepOffWalls(Touched& Told)
{
    static constexpr int32_t kTimes = 2;
    static constexpr float kGap = 0.01f;
    static constexpr float kLeastWay = 0.1f; // metres
    static constexpr float kFastestDown = -0.05f;

    CollisionWorld& World = CollisionWorld::GetInstance();
    const float Whole = tp::K_MATH::GetLength(m_WantedWay);
    const float Radius = GetRadius();
    CVector Next = GetWaist() + GetWay();

    for (int32_t Time = 0; Time < kTimes; ++Time)
    {
        const CollisionHit Hit = World.CheckSphere(Next, Radius, GetCeilingGroups());

        if (!Hit.m_bHit)
        {
            break;
        }

        if (IsInAir())
        {
            Next = Hit.m_Point + Hit.m_Normal * (Radius + kGap);
        }
        else if (!PushOverGround(Next, Hit, Radius + kGap))
        {
            Next = GetWaist();
        }
        else if (!Told.m_bWall)
        {
            Next = Next + GetSlide(tp::K_MATH::Normalize(m_WantedWay), Whole, Whole, Hit.m_Normal);
        }

        SetWay(Next - GetWaist());

        if (!std::exchange(Told.m_bWall, true))
        {
            OnWall(Hit);
        }
    }

    if (const float Most = std::max(Whole, kLeastWay); tp::K_MATH::GetLength(GetWay()) > Most)
    {
        SetWay(tp::K_MATH::Normalize(GetWay()) * Most);
    }

    // Not through the next wall.
    const CVector Way = GetWay();

    if (World.CheckRay(GetWaist(), tp::K_MATH::Normalize(Way), tp::K_MATH::GetLength(Way) + kGap, GetCeilingGroups()).m_bHit)
    {
        if (Way.m_Y >= 0.0f)
        {
            DropWay();
        }
        else
        {
            SetWay({ 0.0f, std::max(Way.m_Y, kFastestDown), 0.0f });
        }
    }
}

/** @brief The last part of 0x140134940 (read). Unlike others they come to the floor also on their way up, and no fall kills them. */
void CActorPartner::KeepToFloor(Touched& Told, float Seconds)
{
    static constexpr float kLeastOverFeet = 0.4f;
    static constexpr float kDepth = 2.5f;
    static constexpr float kNoFloor = 12.5f;     // metres, when there is none
    static constexpr float kSnapToFloor = 0.25f; // metres in a sixtieth of a second, for who stands
    static constexpr float kSnap = 0.05f;
    static constexpr float kLeastFall = 0.001f;
    static constexpr float kHeldDown = -0.0026f;
    static constexpr float kFallsForever = 2.0f; // times the deadly fall, without a floor in sight

    const CVector From = GetPosition();
    const CVector To = From + GetWay();
    const float WayDown = From.m_Y - To.m_Y;
    const float OverFeet = std::max(GetRadius(), kLeastOverFeet);
    const float Above = std::max(WayDown + OverFeet, OverFeet);
    const CollisionHit Below = CollisionWorld::GetInstance().CheckFloor(To, Above, Above + kDepth);

    if (!Below.m_bHit)
    {
        m_FloorDistance = kNoFloor;
        m_FallenWay = -GetWay().m_Y > kLeastFall ? m_FallenWay - GetWay().m_Y : 0.0f;

        if (IsAlive() && m_FallenWay > GetDeadlyFall() * kFallsForever)
        {
            AppearNearPlayer(); // retail lays them down first: 0x140143510, state 12
        }

        return;
    }

    const float Snap = (!IsInAir() && m_RiseSpeed <= 0.0f ? kSnapToFloor : kSnap) * Seconds * kFramesPerSecond;
    m_FloorPoint = Below.m_Point;
    m_FloorNormal = Below.m_Normal;

    if (Below.m_Point.m_Y < To.m_Y - Snap)
    {
        m_FloorDistance = To.m_Y - Below.m_Point.m_Y;
        return;
    }

    SetWay(Below.m_Point - From);
    m_Floor = Below;

    if (m_RiseSpeed > 0.0f)
    {
        return;
    }

    if (IsAlive() && m_FallenWay > GetDeadlyFall())
    {
        AppearNearPlayer();
    }

    if (m_FloorDistance == 0.0f && m_State != State::Jump && m_State != State::Roll)
    {
        m_RiseSpeed = kHeldDown;
    }
    else
    {
        OnLanding(Below);
        m_FloorDistance = 0.0f;
    }

    if (!IsPlainFloor(Below) && Find({ Below.m_Owner.m_Index, Below.m_Owner.m_Serial }) == nullptr)
    {
        OnDeadlyGround(Below);
    }

    m_FallenWay = 0.0f;
    Told.m_bFloor = true;
}

bool CActorPartner::CollideWithLevel(float Seconds, uint32_t /*Frame*/)
{
    m_WantedWay = GetWay();

    if (!CollidesWithLevel())
    {
        return false;
    }

    Touched Told;
    SlideAlongWalls(Told);
    KeepOffWalls(Told);
    KeepToFloor(Told, Seconds);

    return Told.m_bWall || Told.m_bFloor;
}

/** @brief 166: 0x14013F810 (read): past the wall or over it if they can, else along it, to the side to which the player went. */
void CActorPartner::OnWall(const CollisionHit& Wall)
{
    static constexpr float kAgainst = -0.5f;
    static constexpr float kFirstSeconds = 1.0f;
    static constexpr float kHeightWeight = 2.0f;
    static constexpr float kIsWall = 0.6f;  // of the normal, up or down: more is a slope
    static constexpr float kChance = 10.0f; // in a hundred
    static constexpr float kAll = 100.0f;
    static constexpr float kTurnAway = 0.4f; // radians, to either side
    static constexpr float kIsOnTop = 0.75f;
    static constexpr const char* kMapWithoutJumps = "A_SOUTH_MANSION_01";

    const bool IsAgainst = tp::K_MATH::Dot(tp::K_MATH::Normalize(m_WantedWay), Wall.m_Normal) <= kAgainst;

    if (IsInAir() && Wall.m_Normal.m_Y > kIsOnTop && Find({ Wall.m_Owner.m_Index, Wall.m_Owner.m_Serial }) != nullptr)
    {
        m_bIsOnSomebody = true;
    }

    if (m_State == State::Stroll)
    {
        if (IsAgainst && fabsf(Wall.m_Normal.m_Y) < kIsWall && GameRandom::GetFloat(0.0f, kAll) <= kChance)
        {
            m_Yaw.m_Goal = Wrap(GetYawOf(Wall.m_Normal) + GameRandom::GetFloat(-kTurnAway, kTurnAway));
        }

        return;
    }

    if ((m_State != State::Follow && m_State != State::AlongWall) || m_StateTime < kFirstSeconds || !IsAgainst)
    {
        return;
    }

    const bool IsOnlyAlong = strcmp(CGameTask::GetInstance().GetMapName(), kMapWithoutJumps) == 0;

    if (!IsOnlyAlong && RollPast(Wall))
    {
        return;
    }

    if (const JumpKind Kind = IsOnlyAlong ? JumpKind::None : FindJump(m_JumpTo); Kind != JumpKind::None)
    {
        m_JumpsLeft = static_cast<int32_t>(Kind);
        m_Yaw.m_Goal = GetYawOf(m_JumpTo - GetWaist());
        Change(State::Jump);
        return;
    }

    if (m_State == State::AlongWall)
    {
        m_Yaw.m_Goal = GetYawOf(GetWayAlong(Wall.m_Normal, m_bWallIsRight));
        return;
    }

    const int32_t Near = m_Trail.FindNearest(GetWaist(), kHeightWeight);

    if (Near >= 0)
    {
        m_bWallIsRight = tp::K_MATH::Dot(GetWayAlong(Wall.m_Normal, true), m_Trail.Get(Near + 1) - GetWaist()) >= 0.0f;
        Change(State::AlongWall);
    }
}

void CActorPartner::OnTouch(CActor& Other)
{
    static constexpr float kWalksOnIn = 0.5f; // seconds, on the average
    static constexpr float kTurnsIn = 0.1f;
    static constexpr float kIsAhead = 0.2f;

    if (Other.GetKind() & Kind_Enemy)
    {
        return;
    }

    if (m_State == State::Stay && Happens(kWalksOnIn))
    {
        Change(State::Stroll);
    }
    else if (m_State == State::Stroll && Happens(kTurnsIn))
    {
        const CVector Way = tp::K_MATH::Normalize(Other.GetPosition() - GetPosition());

        if (tp::K_MATH::Dot(GetForward(GetMatrix()), Way) > kIsAhead)
        {
            m_Yaw.m_Goal = GetYawOf(Way * -1.0f);
        }
    }
}

/** @brief 165: 0x14013F150 (read). */
void CActorPartner::OnLanding(const CollisionHit& Floor)
{
    static constexpr float kBlend = 0.1f;
    static constexpr float kMissed = 0.3f; // metres
    static constexpr float kLeastPause = 1.5f;
    static constexpr float kMostPause = 2.5f;

    CActorBodyBase::OnLanding(Floor);

    if (m_State != State::Jump)
    {
        return;
    }

    Play(Move::JumpEnd, false, kBlend);
    Change(Find(m_Player) != nullptr && IsPlayerInArea() ? State::Follow : State::Stay);

    // Not at once again, where it has led nowhere.
    if (tp::K_MATH::GetLength(m_JumpFrom - Floor.m_Point) < kMissed)
    {
        m_JumpPause = GameRandom::GetFloat(kLeastPause, kMostPause);
    }
}

/** @brief 326: 0x14013D6A0 (read). */
bool CActorPartner::MayAppear(void) const
{
    return m_Area == kNoArea && !IsLedByScript() && (m_State == State::Stay || m_State == State::Follow || m_State == State::AlongWall);
}

/** @brief With 0x14016E310 (read): somewhere behind the player, more to one side, where there is ground and room. */
void CActorPartner::AppearNearPlayer(void)
{
    static constexpr int32_t kTries = 16;
    static constexpr float kFirstAngle = 0.8f * kPi;
    static constexpr float kNextAngle = -0.125f * kPi;

    if (!m_bMayWarp) // where retail asks for that is inferred
    {
        return;
    }
    static constexpr float kNearest = 0.6f; // metres
    static constexpr float kFarthest = 3.0f;
    static constexpr float kAbove = 1.0f;

    const CActor* const pPlayer = Find(m_Player);

    if (pPlayer == nullptr)
    {
        return;
    }

    CollisionWorld& World = CollisionWorld::GetInstance();
    CVector Found = pPlayer->GetPosition();
    const float Yaw = GetYawOf(GetForward(pPlayer->GetMatrix()));

    for (int32_t Try = 0; Try < kTries; ++Try)
    {
        const float Angle = Yaw + kFirstAngle + static_cast<float>(Try) * kNextAngle;
        const CVector Next = pPlayer->GetPosition() + GetDirectionOf(Angle) * GameRandom::GetFloat(kNearest, kFarthest);
        const CVector Up = { 0.0f, GetWaistOffset().m_Y, 0.0f };

        if (IsBetween(pPlayer->GetWaist(), Next + Up))
        {
            continue;
        }

        const CollisionHit Floor = World.CheckFloor(Next, kAbove, kFarthest);

        if (Floor.m_bHit && !World.CheckSphere(Floor.m_Point + Up, GetRadius(), GetWallGroups()).m_bHit)
        {
            Found = Floor.m_Point;
            break;
        }
    }

    AppearAt(Found);
}

void CActorPartner::AppearAt(const CVector& Place)
{
    CMatrix Matrix = GetMatrix();
    Matrix.SetColumn(tp::K_MATH::kTranslationColumn, Place);
    PlaceAt(Matrix, true);
}

/** @brief In 0x14016EC20 and 0x140141C80 (read): who gets left behind is with the player again. */
void CActorPartner::CheckProgress(void)
{
    static constexpr int32_t kFramesBetweenPlaces = 4;
    static constexpr float kStuck = 5.0f; // metres in three seconds
    static constexpr float kGoesOn = 20.0f;
    static constexpr float kLost = 40.0f;
    static constexpr int32_t kFramesBetweenDoors = 30;
    static constexpr int32_t kDoor = static_cast<int32_t>(ActorMan::ClassNumber::Door);

    const CActor* const pPlayer = Find(m_Player);

    if (m_State != State::Follow && m_State != State::AlongWall)
    {
        m_OwnPlaces.Clear();
    }
    else if (IsTurn(kFramesBetweenPlaces))
    {
        m_OwnPlaces.Add(GetPosition());
    }

    if (m_OwnPlaces.IsFull())
    {
        const float Length = tp::K_MATH::GetLength(m_OwnPlaces.Get(m_OwnPlaces.GetCount() - 1) - m_OwnPlaces.Get(0));

        if (Length < kStuck)
        {
            AppearNearPlayer();
        }
        else if (Length > kGoesOn)
        {
            m_OwnPlaces.Clear();
        }
    }

    if (pPlayer == nullptr || !MayAppear())
    {
        return;
    }

    if (GetDistanceTo(*pPlayer) > kLost)
    {
        m_bIsAway = false;
        AppearNearPlayer();
        return;
    }

    // A door that has closed between them.
    if (IsTurn(kFramesBetweenDoors, GetNumber()))
    {
        const CollisionHit Between = CollisionWorld::GetInstance().CheckLine(GetWaist(), pPlayer->GetWaist(),
                                                                             ToMask(CollisionGroup::Floor) | ToMask(CollisionGroup::Wall));
        const CActor* const pOwner = Between.m_bHit ? Find({ Between.m_Owner.m_Index, Between.m_Owner.m_Serial }) : nullptr;

        if (pOwner != nullptr && pOwner->GetClassNumber() == kDoor)
        {
            AppearNearPlayer();
        }
    }
}

/** @brief 358: a part of 0x140141C80 (read): the trail of the player. */
void CActorPartner::WatchPlayer(float Seconds)
{
    static constexpr int32_t kFramesBetweenPlaces = 8;
    static constexpr float kLeastStep = 0.2f; // metres

    m_Trail.AddTime(Seconds);

    if (const CActor* const pPlayer = Find(m_Player); pPlayer != nullptr && IsTurn(kFramesBetweenPlaces) && !pPlayer->IsInAir())
    {
        m_Trail.Add(pPlayer->GetWaist(), kLeastStep);
    }
}

/** @brief 156: 0x14016EC20 with 0x140183E40 (read), and 358. */
void CActorPartner::LastUpdate(float Seconds)
{
    CActorBodyBase::LastUpdate(Seconds);
    m_OwnEffects.Update(*this);
}

bool CActorPartner::ExecuteThird(float Seconds)
{
    m_FrameSeconds = Seconds;
    m_Sixtieths = std::fmod(m_Sixtieths + Seconds * kFramesPerSecond, kClockEnd);
    m_StateTime += Seconds;
    m_JumpPause = std::max(m_JumpPause - Seconds, 0.0f);
    m_Yaw.Step(Seconds * kFramesPerSecond);
    m_Weight = IsLedByScript() || m_JumpPause > 0.0f ? kImmovable : kWeight;

    const CActor* const pTalkPartner = Find(m_TalkPartner);
    m_HeadLook.SetNoticed(pTalkPartner != nullptr ? pTalkPartner : Find(m_Player));
    m_HeadLook.Choose(Seconds, GetSightPlace()); // that of the body, not of the head: unlike people's it turns all the way

    if (IsLedByScript())
    {
        m_OwnPlaces.Clear();
        ExecuteScript(Seconds);

        return true;
    }

    if (CActor* const pOpponent = FindOpponent())
    {
        Fight(*pOpponent, Seconds);

        return true;
    }

    CheckProgress();
    WatchPlayer(Seconds);

    switch (m_State)
    {
    case State::Follow:
        Follow();
        break;
    case State::Jump:
        Jump(Seconds);
        break;
    case State::Stroll:
        Stroll();
        break;
    case State::AlongWall:
        GoAlongWall(Seconds);
        break;
    case State::Roll:
        Roll(Seconds);
        break;
    default:
        Stay();
        break;
    }

    return true;
}

/** @brief 157: 0x140142890 (read). */
bool CActorPartner::ExecuteFourth(float Seconds)
{
    static constexpr float kGravity = 0.013f; // metres a frame, each frame
    static constexpr float kGravityUp = 0.8f;
    static constexpr float kGravityDown = 0.4f;
    static constexpr float kFastestFall = -0.3f;

    static constexpr float kLongest = 3.0f; // seconds on the head of somebody

    m_OnSomebodySeconds = m_bIsOnSomebody ? m_OnSomebodySeconds + Seconds : 0.0f;
    m_bIsOnSomebody = false;

    if (m_OnSomebodySeconds >= kLongest)
    {
        m_OnSomebodySeconds = 0.0f;
        AppearAt(GetFloor().m_Point);
    }

    const float Frames = Seconds * kFramesPerSecond;

    if (IsInAir() || m_RiseSpeed > 0.0f)
    {
        AddWay({ 0.0f, m_RiseSpeed * Frames, 0.0f });
    }

    m_RiseSpeed = std::max(m_RiseSpeed - Frames * kGravity * (m_RiseSpeed > 0.0f ? kGravityUp : kGravityDown), kFastestFall);

    CMatrix Matrix = tp::K_MATH::MakeRotationY(m_Yaw.m_Value);
    Matrix.SetColumn(tp::K_MATH::kTranslationColumn, GetPosition());
    CActorBodyBase::SetMatrix(Matrix);

    return true;
}

void CActorPartner::AdjustPose(float Seconds) { m_HeadLook.Turn(Seconds, *this); }

// ---- scripts ----------------------------------------------------------------------------------------------------------------------------

void CActorPartner::DoForScript(ScriptAction Action)
{
    m_Action = std::move(Action);
    m_ActionTime = 0.0f;
    m_bIsActionDone = false;

    switch (m_Action.m_Kind)
    {
    case ScriptAction::Kind::None:
        m_State = State::Script; // so that there is a change
        Change(State::Stay);
        return;

    case ScriptAction::Kind::Look:
        m_Yaw.m_Goal = m_Action.m_Yaw;
        Play(Move::LookRound, false, kUsualBlend);
        break;

    case ScriptAction::Kind::Seek:
        Play(m_Action.m_bRuns ? Move::Dash : Move::Walk, true, kUsualBlend);
        break;

    case ScriptAction::Kind::PlayMotion:
    {
        const int32_t Motion = GetMotion().IsCreated() ? GetMotion().Find(m_Action.m_Motion) : MotionPackages::kNoMotion;

        if (Motion == MotionPackages::kNoMotion)
        {
            capgras::Log("a companion has no motion %s", m_Action.m_Motion.c_str());
            m_Action.m_Count = 1; // over at once, which is ours
        }

        Play(Motion, m_Action.m_Count == 0, m_Action.m_BlendFrames / kFramesPerSecond, m_Action.m_SpeedRate, m_Action.m_StartFrame);
        m_Move.reset();
        break;
    }

    default:
        Play(Move::Stand, true, kUsualBlend);
        break;
    }

    m_State = State::Script;
    m_StateTime = 0.0f;
}

/** @brief The script hears that it is done, once. */
void CActorPartner::EndScriptPart(void)
{
    m_bIsActionDone = true;

    if (const auto OnDone = std::exchange(m_Action.m_OnDone, {}))
    {
        OnDone();
    }
}

/** @brief 323: 0x14016D020 (read). */
void CActorPartner::ExecuteScript(float Seconds)
{
    static constexpr float kLooksThere = 0.002f; // radians
    static constexpr float kBlendAfterTurn = 0.5f;

    m_ActionTime += Seconds;

    switch (m_Action.m_Kind)
    {
    case ScriptAction::Kind::Look:
        if (!m_bIsActionDone && fabsf(Wrap(m_Yaw.m_Goal - m_Yaw.m_Value)) <= kLooksThere)
        {
            Play(Move::Stand, true, kBlendAfterTurn);
            EndScriptPart();
        }

        break;

    case ScriptAction::Kind::Seek:
        SeekForScript();
        break;

    case ScriptAction::Kind::PlayMotion:
        AddWay(GetMotionWay());
        m_Yaw.m_Value = m_Yaw.m_Goal = Wrap(m_Yaw.m_Value + GetMotionTurn());

        if (m_bIsActionDone || m_Action.m_Count == 0 || !HasMotionEnded())
        {
            break;
        }

        if (m_Action.m_Count == 1 || m_Action.m_Count == -1)
        {
            if (m_Action.m_Count > 0)
            {
                Play(Move::Stand, true, m_Action.m_BlendFrames / kFramesPerSecond);
            }

            EndScriptPart();
        }
        else
        {
            m_Action.m_Count += m_Action.m_Count > 0 ? -1 : 1;
            const int32_t Motion = GetMotion().Find(m_Action.m_Motion);
            Play(Motion, false, 0.0f, m_Action.m_SpeedRate);
        }

        break;

    default:
        break;
    }

    // Retail steps the turn here once more (0x14016D960): led by a script they turn twice as fast.
    m_Yaw.Step(Seconds * kFramesPerSecond);
}

void CActorPartner::SeekForScript(void)
{
    static constexpr float kPatience = 10.0f; // seconds, then they are there
    static constexpr float kThere = 0.1f;     // metres
    static constexpr float kStandsStill = 0.001f;
    static constexpr float kOwnWay = 0.0925926f; // metres a frame, for a motion that does not go: 0x140AF7DF0

    if (m_bIsActionDone)
    {
        return;
    }

    if (m_ActionTime > kPatience)
    {
        SetPosition(m_Action.m_Goal);
    }

    const CVector Left = OnGround(m_Action.m_Goal - GetPosition());
    const float Length = tp::K_MATH::GetLength(Left);

    if (Length > 0.0f)
    {
        const float Yaw = GetYawOf(Left);
        const float Slower = 1.0f / (1.0f + fabsf(Wrap(Yaw - m_Yaw.m_Value)));
        m_Yaw.m_Goal = Length > kThere ? Yaw : m_Yaw.m_Goal;

        const float Step = tp::K_MATH::GetLength(OnGround(GetMotionWay()));
        const CVector Ahead = GetForward(GetMatrix());
        const CVector Way = Step < kStandsStill ? Ahead * kOwnWay : Ahead * Step;
        const float Going = tp::K_MATH::GetLength(Way) * m_Action.m_SpeedRate * Slower;

        // Not further than there.
        AddWay(Going > Length ? Left : tp::K_MATH::Normalize(Way) * Going);
    }

    if (Length < kThere)
    {
        Play(Move::Stand, true, kUsualBlend);
        EndScriptPart();
    }
}

// ---- Kaine ------------------------------------------------------------------------------------------------------------------------------

const char* CActorKaine::GetMotionName(Move Which) const noexcept
{
    // 0x141129320, by the numbers 0, 1, 2, 13, 28 to 31, 5, 67, 14 to 22, 56, 58, 59, 65, 68 to 70, 36 to 39, 41 to 46, 49 and 24 to 26.
    static constexpr const char* kNames[] = {
        "_01_stay^lo_01", "_01_walk^lo_01", "_01_dash^lo_01", "_01_turn_01",          "_01_jump^s_01",
        "_01_jump^01_01", "_01_jump^02_01", "_01_jump^e_01",  "_01_stayturn^l^lo_01", "_01_escape^f_01",
        "_at_sword^c01_01", "_at_sword^c02_01", "_at_sword^c03_01", "_at_sword^c04_01", "_at_sword^c05_01",
        "_at_sword^c06_01", "_at_sword^t01_01", "_at_sword^t02_01", "_at_sword^t03_01",
        "_df_guardstay^lo_01", "_df_guardwalk^l^lo_01", "_df_guard_01", "_df_break_01",
        "_01_escape^b_01", "_01_escape^l_01", "_01_escape^r_01",
        "_dm_damages^b_01", "_dm_damages^l_01", "_dm_damages^r_01", "_dm_damagem^l_01", "_dm_damagem^r_01",
        "_dm_damagel^f_01", "_dm_damagel^b_01", "_dm_damagel^f^standup_01", "_dm_damagel^b^standup_01",
        "_dm_blow^f_01", "_dm_blow^f^recover_01",
        "_at_magic^c02_01", "_at_magic^c03^s_01", "_at_magic^c03^lo_01",
    };
    static_assert(std::size(kNames) == static_cast<size_t>(Move::Count));

    return kNames[static_cast<size_t>(Which)];
}
