#include "game/CActorPartner.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "capgras/Log.h"
#include "game/ActorPlayable.h"
#include "game/BulletMan.h"
#include "game/CPlayerParam.h"
#include "game/CollisionWorld.h"
#include "game/DamageInfo.h"
#include "game/DamageMan.h"
#include "game/GameRandom.h"
#include "game/ScriptCallbacks.h"
#include "libtp/math/VectorMath.h"

/**
 * @brief How somebody who goes along fights in a mode of their own, which a script gives them (0x140143940). Retail has all of it in the
 * same functions with which they fight beside the player; that is not built.
 */

using tp::K_MATH::CVector;

static constexpr float kFramesPerSecond = 60.0f;
static constexpr float kUsualBlend = 0.2f; // 0x140ABEBE4
static constexpr float kPercent = 100.0f;
static constexpr int32_t kSecondOfThree = 1; // whose numbers in CPlayerParam

/** @brief One blow of the nine: 0x141101940, 56 bytes each (measured), without what only the look of it needs. */
struct PartnerBlow
{
    struct Span
    {
        float m_From;
        float m_To;
    };

    Span m_Hits[3];     // frames; the places of the model go with the number of the span
    float m_Next;       // the frame from which on the next one comes
    float m_Strength;   // parts of their attack
    float m_Bonus;      // DamageInfo::m_Bonus
    float m_ThrowForce; // DamageInfo::m_ThrowForce
    uint32_t m_Flags;
    int32_t m_Guard; // against the guard of whoever is hit
};

static constexpr PartnerBlow::Span kNever = { -1.0f, -1.0f };
static constexpr float kNoNext = 999.0f;

static constexpr PartnerBlow kBlows[CActorPartner::kBlowCount] = {
    { { { 19.0f, 23.0f }, kNever, kNever }, 32.0f, 1.0f, 0.0f, 0.0f, 0x200, 20 },
    { { kNever, { 19.0f, 23.0f }, kNever }, 30.0f, 1.0f, 0.0f, 0.0f, 0x200, 20 },
    { { { 24.0f, 26.0f }, { 24.0f, 26.0f }, kNever }, 31.0f, 1.05f, 0.3f, 0.0f, 0x208, 20 },
    { { { 19.0f, 23.0f }, kNever, kNever }, 25.0f, 1.0f, 0.05f, 0.0f, 0x208, 20 },
    { { kNever, { 28.0f, 33.0f }, kNever }, 37.0f, 1.0f, 0.0f, 0.0f, 0x208, 20 },
    { { { 29.0f, 34.0f }, { 29.0f, 34.0f }, kNever }, kNoNext, 1.2f, 1.0f, 1.0f, 0x300, 190 },
    { { { 22.0f, 65.0f }, { 22.0f, 55.0f }, kNever }, kNoNext, 1.0f, 0.2f, 1.0f, 0x300, 190 },
    { { { 32.0f, 35.0f }, { 40.0f, 43.0f }, { 60.0f, 64.0f } }, kNoNext, 1.0f, 0.0f, 0.0f, 0x200, 50 },
    { { { 18.0f, 55.0f }, kNever, kNever }, kNoNext, 1.1f, 2.0f, 1.0f, 0x12A, 0 },
};

static constexpr int32_t kThrowingBlow = 5; // the end of a chain, and what they answer with after a fall
static constexpr int32_t kLeap = 8;

static CVector OnGround(const CVector& Way) noexcept { return { Way.m_X, 0.0f, Way.m_Z }; }
static float GetYawOf(const CVector& Way) noexcept { return std::atan2(Way.m_X, Way.m_Z); }

// ---- the mode ---------------------------------------------------------------------------------------------------------------------------

void CActorPartner::SetFightMode(FightMode New) noexcept
{
    static constexpr float kFirstLeapAfter = 15.0f; // seconds
    using Flags = Param::ParameterSetAccessor;

    if (New == FightMode::Unknown1)
    {
        capgras::NotBuilt(0x140143940, "a fight mode of a companion that no script asks for");
        New = FightMode::Own;
    }

    CPlayerParam& Numbers = CPlayerParam::Get(kSecondOfThree);
    const bool IsOwn = New == FightMode::Own;
    m_FightMode = New;
    SetKind(IsOwn ? Kind_Enemy : Kind_Companion);
    SetParameters(IsOwn ? &Numbers : nullptr); // beside the player nobody hurts them yet
    Numbers.SetFlag(Flags::Flag_NeverDies, IsOwn);

    if (IsOwn)
    {
        Numbers.SetFlag(Flags::Flag_Alive, true);
        m_LeapPause = kFirstLeapAfter;
    }
    else
    {
        m_bIsBlown = false;
        m_Push = {};
        Change(State::Stay);
    }
}

void CActorPartner::SetFixedLevel(int32_t Level) noexcept
{
    CPlayerParam::Get(kSecondOfThree).SetLevel(Level >= 0 ? Level : CPlayerParam::Get(0).GetLevel(), true, true);
}

float CActorPartner::GetLifeShare(void) const noexcept
{
    const Param::ParameterSetAccessor* const pNumbers = GetParameters();

    return pNumbers != nullptr && pNumbers->GetMaxLife() > 0
               ? static_cast<float>(pNumbers->GetLife()) / static_cast<float>(pNumbers->GetMaxLife())
               : 1.0f;
}

bool CActorPartner::IsInFirstPart(void) const noexcept
{
    static constexpr float kAlmostAll = 0.9f;

    return m_FightMode == FightMode::Own && !m_bMayUseMagic && GetLifeShare() > kAlmostAll;
}

CActor* CActorPartner::FindOpponent(void) const noexcept
{
    CActor* const pPlayer = m_FightMode == FightMode::Own ? Find(m_Player) : nullptr;

    return pPlayer != nullptr && pPlayer->IsAlive() ? pPlayer : nullptr;
}

/** @brief Retail asks many of its chances anew in every picture, of which it has sixty in a second. */
bool CActorPartner::HappensInSixtieth(float Percent) const noexcept
{
    const float Never = std::pow(1.0f - Percent / kPercent, m_FrameSeconds * kFramesPerSecond);

    return GameRandom::GetFloat(0.0f, 1.0f) >= Never;
}

// ---- what they do -----------------------------------------------------------------------------------------------------------------------

void CActorPartner::Fight(CActor& Whom, float Seconds)
{
    m_BlowPause = std::max(m_BlowPause - Seconds, 0.0f);
    m_LeapPause = std::max(m_LeapPause - Seconds, 0.0f);
    m_ApproachPause = std::max(m_ApproachPause - Seconds, 0.0f);
    GoWithPush(Seconds * kFramesPerSecond);

    // In 0x140141C80 (read): in the second part their magic never lasts for long, but it comes back at once.
    if (RagesNow())
    {
        static constexpr float kMagicPerSecond = 4.0f * kFramesPerSecond;

        CPlayerParam& Numbers = CPlayerParam::Get(kSecondOfThree);
        Numbers.SetMagic(Numbers.GetMagic() + kMagicPerSecond * Seconds);
        capgras::NotBuilt(0x140133650, "how a companion looks and sounds while she rages");
    }

    switch (m_State)
    {
    case State::Approach:
        Approach(Whom);
        break;
    case State::Strike:
        Strike(Whom);
        break;
    case State::Watch:
        Watch(Whom);
        break;
    case State::Thrown:
        GoThrown(Seconds);
        break;
    case State::Shoot:
    case State::ShootStrongly:
        GoOnWithMagic(Whom);
        break;
    case State::Step:
        if (HasMotionEnded())
        {
            Change(State::Stay);
        }

        break;
    default:
        StayInFight(Whom);
        break;
    }
}

float CActorPartner::GetMotionFrame(void) const noexcept
{
    const auto* const pChannel = GetMotion().GetChannel(0);

    return pChannel != nullptr && pChannel->GetCurrent() != nullptr ? pChannel->GetCurrent()->GetFrame() : 0.0f;
}

float CActorPartner::GetReachTo(const CActor& Whom) const noexcept
{
    return tp::K_MATH::GetLength(Whom.GetWaist() - GetWaist()) - Whom.GetRadius();
}

/** @brief 0x140143F20 (read). */
void CActorPartner::TurnTo(const CActor& Whom) noexcept
{
    const CVector Way = OnGround(Whom.GetWaist() - GetPosition());

    if (tp::K_MATH::HasLength(Way))
    {
        m_Yaw.m_Goal = GetYawOf(Way);
    }
}

/** @brief 0x14013CFE0 (read). */
bool CActorPartner::MayStrike(const CActor& Whom) const noexcept
{
    static constexpr float kReach = 2.0f; // 1.7 beside the player

    return m_bMayAttack && GetReachTo(Whom) < kReach;
}

/** @brief 305: 0x14013B110 (read), when there is somebody to fight; the orders to keep away in the first part are not built. */
void CActorPartner::StayInFight(const CActor& Whom)
{
    static constexpr float kWatchEvery = 1.5f; // seconds, on the average
    static constexpr float kApproachEvery = 0.1f;

    if (m_Move != Move::Stand && IsMotionFree())
    {
        Play(Move::Stand, true, kUsualBlend);
    }

    TurnTo(Whom);

    if (m_BlowPause > 0.0f)
    {
        return;
    }

    if (TryMagic(Whom))
    {
        return;
    }

    if (!MayStrike(Whom))
    {
        if (Happens(kApproachEvery))
        {
            Change(State::Approach);
        }

        return;
    }

    if (Happens(kWatchEvery))
    {
        Change(State::Watch);

        return;
    }

    StartBlows(0, static_cast<int32_t>(GameRandom::Get() % 5) + 2);
}

/** @brief 306: 0x1401394A0 (read) for a mode of their own, without places where a script or they themselves want to be. */
void CActorPartner::Approach(const CActor& Whom)
{
    static constexpr float kRunsFrom = 1.0f; // metres; beside the player 2.8
    static constexpr float kLeapFrom = 3.0f;
    static constexpr float kLeapTo = 10.0f;
    static constexpr float kLeapHeight = 1.0f;
    static constexpr float kLeapChance = 5.0f; // percent
    static constexpr float kStrikeChance = 75.0f;
    static constexpr float kTooNear = 1.5f;
    static constexpr float kTooNearChance = 10.0f;
    static constexpr float kFaster = 1.1f; // than their motion

    TurnTo(Whom);

    if (MayStrike(Whom))
    {
        if (GameRandom::GetFloat(0.0f, kPercent) <= kStrikeChance)
        {
            StartBlows(0, static_cast<int32_t>(GameRandom::Get() % 5) + 2);
        }
        else
        {
            Change(State::Watch);
        }

        return;
    }

    if (m_ApproachPause <= 0.0f && TryMagic(Whom))
    {
        return;
    }

    const CVector Way = Whom.GetWaist() - GetWaist();
    const float Distance = tp::K_MATH::GetLength(OnGround(Way));

    if (m_bMayAttack && m_LeapPause <= 0.0f && Distance > kLeapFrom && Distance < kLeapTo && std::fabs(Way.m_Y) < kLeapHeight &&
        HappensInSixtieth(kLeapChance))
    {
        static constexpr float kNextLeapAfter = 5.0f; // seconds
        static constexpr float kNextInSecondPart = 10.0f;

        m_LeapPause = m_bMayUseMagic ? kNextInSecondPart : kNextLeapAfter;
        StartBlows(kLeap, kLeap + 1);

        return;
    }

    if (Distance < kTooNear && HappensInSixtieth(kTooNearChance))
    {
        Change(State::Watch);

        return;
    }

    GoWith(Distance > kRunsFrom ? Move::Dash : Move::Walk);
    const CVector Step = GetMotionWay() * kFaster;

    if (MayGo(Step))
    {
        AddWay(Step);
    }
}

/** @brief 311: 0x1401379F0 (read): on guard, for the first part of the fight only. */
void CActorPartner::Watch(const CActor& Whom)
{
    static constexpr float kKeepsAwayEvery = 5.0f; // seconds, on the average
    static constexpr float kFarthest = 15.0f;
    static constexpr float kTurns = 0.1f; // radians

    TurnTo(Whom);

    if (tp::K_MATH::GetLength(Whom.GetPosition() - GetPosition()) > kFarthest || Happens(kKeepsAwayEvery))
    {
        Change(State::Approach);

        return;
    }

    const float Left = std::remainder(m_Yaw.m_Goal - m_Yaw.m_Value, 2.0f * std::numbers::pi_v<float>);
    const Move Wanted = std::fabs(Left) > kTurns ? Move::GuardTurn : Move::GuardStand;

    if (m_Move != Wanted && IsMotionFree())
    {
        const int32_t Motion = GetMotion().IsCreated() ? GetMotion().Find(GetMotionName(Wanted)) : -1;
        Play(Motion, true, kUsualBlend, Wanted == Move::GuardTurn && Left < 0.0f ? -1.0f : 1.0f);
        m_Move = Wanted;
    }
}

// ---- blows ------------------------------------------------------------------------------------------------------------------------------

void CActorPartner::StartBlows(int32_t First, int32_t Last)
{
    static constexpr float kBlend = 0.1f;
    static constexpr int32_t kKindOfHit = 2;

    m_Blow = First;
    m_LastBlow = std::clamp(Last, First + 1, kBlowCount);
    Play(static_cast<Move>(static_cast<int32_t>(Move::FirstBlow) + First), false, kBlend);

    for (uint32_t& Id : m_BlowIds)
    {
        Id = DamageMan::GetInstance().MakeBlow(kKindOfHit);
    }

    Change(State::Strike);
}

/** @brief 309: 0x140136770 (read). */
void CActorPartner::Strike(const CActor& Whom)
{
    static constexpr float kPause = 1.0f; // seconds; 0.5 beside the player
    static constexpr float kLeapPushAt = 16.0f;
    static constexpr float kLeapPush = 1.2f;
    static constexpr float kLeapPushRate = 0.11f;

    const float Frame = GetMotionFrame();
    const float Before = Frame - m_FrameSeconds * kFramesPerSecond;

    if (m_Blow == kLeap && Before < kLeapPushAt && Frame >= kLeapPushAt)
    {
        SetPush(GetMatrix().GetColumn(tp::K_MATH::kForwardColumn) * kLeapPush, kLeapPushRate);
    }

    if (Frame > kBlows[m_Blow].m_Next && m_Blow + 1 < m_LastBlow)
    {
        StartBlows(m_Blow + 1, m_LastBlow);
    }
    else if (HasMotionEnded())
    {
        m_BlowPause = kPause;
        Change(State::Stay);

        return;
    }

    AddBlowHits();
    AddWay(GetMotionWay());

    if (m_Blow <= kThrowingBlow)
    {
        TurnTo(Whom);
    }
}

void CActorPartner::AddBlowHits(void)
{
    static constexpr float kBallRadius = 0.8f;
    static constexpr float kLastForce = 1.4f; // of the third hit of the seventh blow, which throws
    static constexpr int32_t kLastGuard = 190;
    static constexpr int32_t kSeventh = 7;
    static constexpr int32_t kEndurance = 5; // 0x1411016F8

    // The two ends of a weapon, or of what else strikes, by the span; and those of the seventh blow. 0x141101B38 (measured).
    static constexpr int32_t kPlaces[kSpansOfBlow][2] = { { 0, 1 }, { 7, 8 }, { 5, 157 } };
    static constexpr int32_t kPlacesOfSeventh[2] = { 5, 157 };

    const float Frame = GetMotionFrame();
    const PartnerBlow& Blow = kBlows[m_Blow];

    if (GetParameters() == nullptr)
    {
        return;
    }

    for (size_t Index = 0; Index < kSpansOfBlow; ++Index)
    {
        const PartnerBlow::Span& Span = Blow.m_Hits[Index];

        if (Frame < Span.m_From || Frame >= Span.m_To)
        {
            continue;
        }

        const bool IsLastOfSeventh = m_Blow == kSeventh && Index + 1 == kSpansOfBlow;

        DamageInfo Hit;
        Hit.m_Attacker = GetHandle();
        Hit.m_Kind = 2;
        Hit.m_Blow = m_BlowIds[Index];
        Hit.m_Life = static_cast<int32_t>(static_cast<float>(GetParameters()->GetAttack()) * Blow.m_Strength);
        Hit.m_Endurance = kEndurance;
        Hit.m_Guard = IsLastOfSeventh ? kLastGuard : Blow.m_Guard;
        Hit.m_Bonus = Blow.m_Bonus;
        Hit.m_ThrowForce = IsLastOfSeventh ? kLastForce : Blow.m_ThrowForce;
        Hit.m_Flags = Blow.m_Flags | DamageFlag_HitsBullet | DamageFlag_HitsBullets | DamageFlag_InWorld |
                      (IsLastOfSeventh ? DamageFlag_ThrowsFar | DamageFlag_Unknown200 : 0u);
        Hit.m_Direction = GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
        Hit.m_Teams = GetTargets();
        Hit.m_Size = kBallRadius;

        for (const int32_t Place : m_Blow == kSeventh ? kPlacesOfSeventh : kPlaces[Index])
        {
            if (HasPart(Place))
            {
                Hit.m_Point = GetPartPlace(Place).GetColumn(tp::K_MATH::kTranslationColumn);
                DamageMan::GetInstance().Add(Hit);
            }
        }
    }
}

// ---- magic ------------------------------------------------------------------------------------------------------------------------------

/** @brief 0x14013D4C0 (read). */
bool CActorPartner::MayUseMagicOn(const CActor& Whom) const
{
    static constexpr float kFarthest = 20.0f; // more against three bosses, whom only the player fights
    static constexpr uint32_t kInWay = 0x43;  // groups of the collision

    if (!m_bMayUseMagic || GetReachTo(Whom) >= kFarthest)
    {
        return false;
    }

    const CollisionHit Between = CollisionWorld::GetInstance().CheckLine(GetWaist(), Whom.GetWaist(), kInWay);

    return !Between.m_bHit || CActor::Find({ Between.m_Owner.m_Index, Between.m_Owner.m_Serial }) == &Whom;
}

/** @brief 365: 0x140144570 (read), which chooses between a shot and a stronger one. */
bool CActorPartner::TryMagic(const CActor& Whom)
{
    static constexpr float kChance = 6.0f; // percent, in a rage
    static constexpr float kCost = 35.0f;
    static constexpr float kStrongCost = 85.0f;
    static constexpr float kSameHeight = 1.5f; // metres
    static constexpr float kFlat = 0.35f;      // radians
    static constexpr float kPlainChance = 80.0f;
    static constexpr float kStrongChance = 10.0f; // from another height
    static constexpr float kBlend = 0.1f;
    static constexpr float kStrongBlend = 0.8f;
    static constexpr float kStrongFrom = 185.0f; // frame
    static constexpr float kNextBlend = 0.05f;

    CPlayerParam& Numbers = CPlayerParam::Get(kSecondOfThree);

    if (Numbers.GetMagic() < kCost || !HappensInSixtieth(kChance) || !MayUseMagicOn(Whom))
    {
        return false;
    }

    const CVector Way = Whom.GetWaist() - GetWaist();
    const float Height = std::fabs(Way.m_Y);
    const bool IsLevel = Height <= kSameHeight && std::atan2(Height, tp::K_MATH::GetLength(OnGround(Way))) <= kFlat;
    const float Dice = GameRandom::GetFloat(0.0f, kPercent);
    const bool IsStrong = IsLevel ? Dice > kPlainChance : Dice <= kStrongChance;

    if (Numbers.GetMagic() < (IsStrong ? kStrongCost : kCost))
    {
        return false;
    }

    Numbers.SetMagic(Numbers.GetMagic() - (IsStrong ? kStrongCost : kCost));
    TurnTo(Whom);
    m_bHasShot = false;
    m_Push = {};

    if (IsStrong)
    {
        const int32_t Motion = GetMotion().IsCreated() ? GetMotion().Find(GetMotionName(Move::StrongMagicBegins)) : -1;
        Play(Motion, false, kStrongBlend, 1.0f, kStrongFrom);
        m_Move = Move::StrongMagicBegins;
        PlayNext(Move::StrongMagic, false, kNextBlend);
    }
    else
    {
        Play(Move::Magic, false, kBlend);
    }

    Change(IsStrong ? State::ShootStrongly : State::Shoot);

    return true;
}

/** @brief 369 and 370: 0x14013A3A0 and 0x140139050 (read), but for the light at their hands (effect 0x1396). */
void CActorPartner::GoOnWithMagic(const CActor& Whom)
{
    static constexpr float kTurnsUntil = 28.0f; // frames
    static constexpr float kStrongTurnsUntil = 75.0f;
    static constexpr float kShootsAt = 36.0f;
    static constexpr float kStrongShootsAt = 77.0f;
    static constexpr int32_t kBullet = 102;
    static constexpr int32_t kStrongBullet = 130;
    static constexpr int32_t kHand = 1;
    static constexpr int32_t kStrongPlace = 8;
    static constexpr float kAhead = 0.6f; // a cosine: whoever is further aside is not aimed at

    const bool IsStrong = m_State == State::ShootStrongly;
    const bool IsBeginning = m_Move == Move::StrongMagicBegins;
    const float Frame = GetMotionFrame();

    if (IsBeginning || Frame < (IsStrong ? kStrongTurnsUntil : kTurnsUntil))
    {
        TurnTo(Whom);
    }

    if (!IsBeginning && !m_bHasShot && Frame >= (IsStrong ? kStrongShootsAt : kShootsAt))
    {
        const int32_t Part = IsStrong ? kStrongPlace : kHand;
        const CVector From = HasPart(Part) ? GetPartPlace(Part).GetColumn(tp::K_MATH::kTranslationColumn) : GetWaist();
        const CVector Ahead = GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
        const CVector ToThem = tp::K_MATH::Normalize(Whom.GetWaist() - From);
        const CVector Way = tp::K_MATH::DotProduct(ToThem, Ahead) >= kAhead ? ToThem : Ahead;

        BulletShot Shot;
        Shot.m_Number = IsStrong ? kStrongBullet : kBullet;
        Shot.m_Strength = static_cast<float>(CPlayerParam::Get(kSecondOfThree).GetMagicAttack_maybe());
        Shot.m_Shooter = GetHandle();
        Shot.m_Kinds = GetTargets();
        Shot.m_Place = tp::K_MATH::MakeRotationY(GetYawOf(Way)) * tp::K_MATH::MakeRotationX(-std::asin(std::clamp(Way.m_Y, -1.0f, 1.0f)));
        Shot.m_Place.SetColumn(tp::K_MATH::kTranslationColumn, From);
        BulletMan::GetInstance().Make(Shot);
        m_bHasShot = true;
    }

    if (HasMotionEnded() && !m_Next)
    {
        Change(State::Stay);
    }
}

// ---- being hit --------------------------------------------------------------------------------------------------------------------------

float CActorPartner::GetEvadeChance(const DamageInfo& Hit) noexcept
{
    static constexpr float kUsual = 40.0f; // 60 for a blow that comes down steeply: it is not known here which do
    static constexpr float kInFirstPart = 10.0f;
    static constexpr float kInRage = 15.0f;
    static constexpr float kLate = 0.9f; // of the life
    static constexpr int32_t kFirstOfMagic = 6;
    static constexpr int32_t kLastOfMagic = 7;
    static constexpr int32_t kLeastMagicHits = 4;

    float Chance = IsInFirstPart() ? kInFirstPart : kUsual;

    if (Hit.m_Number >= kFirstOfMagic && Hit.m_Number <= kLastOfMagic)
    {
        const bool IsTime = IsInFirstPart() && m_MagicHits >= kLeastMagicHits + static_cast<int32_t>(GameRandom::Get() % 2);
        m_MagicHits = IsInFirstPart() && !IsTime ? m_MagicHits + 1 : 0;
        Chance = IsTime ? kPercent : 0.0f;
    }
    else
    {
        m_MagicHits = 0;
    }

    if (RagesNow() && !Hit.Has(DamageFlag_Throws | DamageFlag_ThrowsFar))
    {
        Chance = kInRage;
    }

    return GetLifeShare() <= kLate && !m_bMayUseMagic && !std::exchange(m_bHasEvadedLate, true) ? kPercent : Chance;
}

/** @brief 0x140134540 (read in parts): nothing in the way, and a floor there. */
bool CActorPartner::HasRoom(const CVector& Way) const
{
    static constexpr float kLength = 6.0f; // metres
    static constexpr float kDepth = 3.0f;
    static constexpr CVector kKnee = { 0.0f, 0.5f, 0.0f };

    CollisionWorld& World = CollisionWorld::GetInstance();
    const CVector From = GetPosition() + kKnee;

    return !World.CheckRay(From, Way, kLength, GetWallGroups()).m_bHit && World.CheckFloor(From + Way * kLength, 0.0f, kDepth).m_bHit;
}

/** @brief 0x1401442F0 and a part of 0x140140370 (read). */
bool CActorPartner::StepAside(void)
{
    static constexpr float kBackChance = 70.0f; // percent
    static constexpr float kBlend = 0.05f;
    static constexpr float kPush = 0.5f;
    static constexpr float kPushRate = 0.07f;

    const CVector Ahead = GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
    const CVector Left = GetMatrix().GetColumn(tp::K_MATH::kLeftColumn);
    const bool LeftFirst = (GameRandom::Get() & 1) != 0;

    struct Side
    {
        Move m_Move;
        CVector m_Way;
    };

    const Side Back = { Move::StepBack, Ahead * -1.0f };
    const Side Sides[] = { { Move::StepLeft, Left }, { Move::StepRight, Left * -1.0f } };
    const Side* pTaken = GameRandom::GetFloat(0.0f, kPercent) <= kBackChance && HasRoom(Back.m_Way) ? &Back : nullptr;

    for (const size_t Index : { LeftFirst ? 0u : 1u, LeftFirst ? 1u : 0u })
    {
        pTaken = pTaken == nullptr && HasRoom(Sides[Index].m_Way) ? &Sides[Index] : pTaken;
    }

    if (pTaken == nullptr)
    {
        return false;
    }

    Play(pTaken->m_Move, false, kBlend);
    SetPush(pTaken->m_Way * kPush, kPushRate);
    m_Yaw.m_Goal = m_Yaw.m_Value;
    Change(State::Step);

    return true;
}

bool CActorPartner::HoldGuard(const DamageInfo& Hit, DamageResult& Result)
{
    static constexpr float kBlend = 0.05f;
    static constexpr float kPush = 0.18f;
    static constexpr float kPushRate = 0.08f;

    const bool IsOnGuard = m_Move == Move::GuardStand || m_Move == Move::GuardTurn || m_Move == Move::GuardHit;
    const CVector Push = Hit.GetPush(*this);
    const bool IsFromAhead = tp::K_MATH::DotProduct(Push, GetMatrix().GetColumn(tp::K_MATH::kForwardColumn)) < 0.0f;

    if (!IsOnGuard || Hit.Has(DamageFlag_SparesGuard) || !(IsFromAhead || Hit.Has(DamageFlag_Magic_maybe)))
    {
        return false;
    }

    Param::ParameterSetAccessor& Numbers = *GetParameters();
    Numbers.SetGuard(Numbers.GetGuard() - Hit.m_Guard);
    capgras::NotBuilt(0x140357F70, "the sparks and the sound of a companion's guard");

    if (Numbers.GetGuard() > 0)
    {
        Play(Move::GuardHit, false, kBlend);
        Result.m_Flags |= DamageResult_GuardHeld;
    }
    else
    {
        const bool WasInFirstPart = IsInFirstPart();
        Play(Move::GuardBreak, false, kBlend);
        Numbers.SetGuard(Numbers.GetMaxGuard());
        Result.m_Flags |= DamageResult_GuardEmpty;

        if (WasInFirstPart)
        {
            Change(State::Thrown);
        }
    }

    SetPush(Push * (Hit.m_Bonus * kPush), kPushRate);

    return true;
}

void CActorPartner::Reel(const DamageInfo& Hit)
{
    static constexpr float kEnd = 0.6f; // of the life, while magic is forbidden
    static constexpr int32_t kIsBeaten = 244;
    static constexpr float kBlend = 0.05f;
    static constexpr float kFallBlend = 0.2f;
    static constexpr float kRise = 0.18f; // metres in a sixtieth of a second
    static constexpr float kLeastWay = 0.35f * 0.3f;
    static constexpr float kMostWay = 0.6f * 0.3f;

    const CVector Push = Hit.GetPush(*this);
    const bool IsFromAhead = tp::K_MATH::DotProduct(Push, GetMatrix().GetColumn(tp::K_MATH::kForwardColumn)) < 0.0f;
    const bool IsToLeft = tp::K_MATH::DotProduct(Push, GetMatrix().GetColumn(tp::K_MATH::kLeftColumn)) > 0.0f;

    if (!m_bMayUseMagic && GetLifeShare() <= kEnd)
    {
        Play(IsFromAhead ? Move::FallFromAhead : Move::FallFromBehind, false, kBlend);
        Change(State::Thrown);
        ScriptCallbacks::GetInstance().AnnounceMessage(kIsBeaten);

        return;
    }

    if (IsInAir() || Hit.Has(DamageFlag_Throws | DamageFlag_ThrowsFar))
    {
        m_BlownWay = tp::K_MATH::Normalize(OnGround(Push)) * (Hit.m_ThrowForce * GameRandom::GetFloat(kLeastWay, kMostWay));
        m_RiseSpeed = IsInAir() ? 0.0f : kRise;
        m_bIsBlown = true;
        Play(Move::Blown, false, kFallBlend);
        Change(State::Thrown);

        return;
    }

    // Nothing stops the two strongest of their blows.
    if (m_State == State::Strike && m_Blow > kThrowingBlow && m_Blow < kLeap)
    {
        return;
    }

    if (Hit.Has(DamageFlag_Heavy))
    {
        Play(IsFromAhead ? Move::FallFromAhead : Move::FallFromBehind, false, kBlend);
        PlayNext(IsFromAhead ? Move::RiseAfterAhead : Move::RiseAfterBehind, false, kBlend);
    }
    else if (Hit.Has(DamageFlag_Middle))
    {
        Play(IsToLeft ? Move::ReelMoreLeft : Move::ReelMoreRight, false, kBlend);
    }
    else
    {
        Play(!IsFromAhead ? Move::ReelBack : IsToLeft ? Move::ReelLeft : Move::ReelRight, false, kBlend);
    }

    Change(State::Thrown);
}

bool CActorPartner::TakeHit(DamageInfo& Hit, DamageResult& Result, int32_t Ball)
{
    if (m_FightMode != FightMode::Own || !IsAlive())
    {
        return CActorBodyBase::TakeHit(Hit, Result, Ball);
    }

    // Who lies there at the end of the first part is left alone.
    if (m_State == State::Thrown && (m_Move == Move::FallFromAhead || m_Move == Move::FallFromBehind) && !m_Next)
    {
        return false;
    }

    if (!Hit.Has(DamageFlag_Unknown1000000))
    {
        const bool IsShooting = m_State == State::Shoot || m_State == State::ShootStrongly;

        if (m_BlowPause <= 0.0f && !IsInAir() && !IsShooting && GameRandom::GetFloat(0.0f, kPercent) < GetEvadeChance(Hit) && StepAside())
        {
            return false;
        }

        if (HoldGuard(Hit, Result))
        {
            return true;
        }
    }

    if (!CActorBodyBase::TakeHit(Hit, Result, Ball))
    {
        return false;
    }

    if (!Hit.Has(DamageFlag_Unknown1000000))
    {
        Reel(Hit);
    }

    return true;
}

/** @brief 315: 0x1401370A0 (read). */
void CActorPartner::GoThrown(float Seconds)
{
    static constexpr float kRecoversAt = 23.0f; // frames
    static constexpr float kRecoverChance = 50.0f; // percent; which number belongs to which mode was not followed (inferred)
    static constexpr float kRecoverRise = 0.15f;
    static constexpr float kAnswersAt = 18.0f;
    static constexpr float kAnswerChance = 30.0f;
    static constexpr float kBlend = 0.05f;

    const float Frame = GetMotionFrame();
    const float Before = Frame - Seconds * kFramesPerSecond;

    if (m_bIsBlown)
    {
        AddWay(m_BlownWay * (Seconds * kFramesPerSecond));
        m_Yaw.m_Goal = tp::K_MATH::HasLength(m_BlownWay) ? GetYawOf(m_BlownWay * -1.0f) : m_Yaw.m_Goal;

        if (Before < kRecoversAt && Frame >= kRecoversAt && GameRandom::GetFloat(0.0f, kPercent) <= kRecoverChance)
        {
            Play(Move::BlownRecovers, false, kBlend);
            m_RiseSpeed = kRecoverRise;
            m_bIsBlown = false;
        }
    }
    else
    {
        AddWay(GetMotionWay());
    }

    if (m_Move == Move::BlownRecovers && Before < kAnswersAt && Frame >= kAnswersAt &&
        GameRandom::GetFloat(0.0f, kPercent) <= kAnswerChance)
    {
        StartBlows(kThrowingBlow, kThrowingBlow + 1);

        return;
    }

    const bool LiesThere = (m_Move == Move::FallFromAhead || m_Move == Move::FallFromBehind) && !m_Next; // until a script goes on

    if (HasMotionEnded() && !m_Next && !IsInAir() && !LiesThere)
    {
        m_bIsBlown = false;
        Change(State::Stay);
    }
}

// ---- pushes -----------------------------------------------------------------------------------------------------------------------------

/** @brief 0x1400E3920 (read). */
void CActorPartner::SetPush(const CVector& Way, float Rate) noexcept
{
    m_Push = Way;
    m_PushRate = Rate;
}

/** @brief As far in one long step as in many short ones, as CActorVehicle does. */
void CActorPartner::GoWithPush(float Frames) noexcept
{
    static constexpr float kWeakest = 0.0005f; // the square of its length: 0x140D4F020

    if (tp::K_MATH::DotProduct(m_Push, m_Push) < kWeakest)
    {
        m_Push = {};

        return;
    }

    const float Rest = std::pow(1.0f - m_PushRate, Frames);
    AddWay(m_Push * ((1.0f - Rest) / m_PushRate));
    m_Push = m_Push * Rest;
}
