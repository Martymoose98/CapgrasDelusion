#include "game/CActorGretel.h"

#include <cmath>

#include "game/CStateBattle_Hansel.h"
#include "game/DamageInfo.h"
#include "game/StateMessages.h"

using tp::K_MATH::CVector;

// Groups of the parts of its model: whole, and as it lies there in the end.
static constexpr uint32_t kWholeParts = 0;
static constexpr uint32_t kBrokenParts = 1;

static constexpr float kShareOfRage = 0.4f; // of its life, at which it begins to rage

void CActorGretel::Begin(void)
{
    static constexpr uint32_t kNotYet[] = { kBrokenParts, 2, 200 };

    CActorHansel::Begin();
    ShowParts(kWholeParts, true);

    for (const uint32_t Group : kNotYet)
    {
        ShowParts(Group, false);
    }
}

void CActorGretel::StartBattle(HanselDeed First) { GetWishes().Change<CStateBattle_Gretel>(*this, First); }

float CActorGretel::GetApproachSpeed(void) const noexcept
{
    static constexpr float kUsual = 0.6f;

    return GetMood() == Mood::Rages ? CActorHansel::GetApproachSpeed() : kUsual;
}

int32_t CActorGretel::HandleScriptMessage(int32_t Number, int32_t Value)
{
    static constexpr int32_t kMayFight = 303;

    if (Number == kMayFight)
    {
        StateMessages::GetInstance().Send(StateMessage::kMayFight, *this, *this);

        return 0;
    }

    return CActorHansel::HandleScriptMessage(Number, Value);
}

void CActorGretel::SetMood(Mood New)
{
    static constexpr float kUsual = 1.2f;
    static constexpr float kFast = 1.4f;
    static constexpr uint32_t kEyes = 1205;

    CActorHansel::SetMood(New, New == Mood::Rages ? kFast : kUsual);
    UpdateEyes(kEyes);
}

void CActorGretel::SetPhase(Phase New)
{
    EnterPhase(New);

    if (New != Phase::Statue)
    {
        GetNumbers().SetLife(New == kRages ? GetPartOfLife(kShareOfRage) : GetNumbers().GetMaxLife());
        SetMood(New == kRages ? Mood::Rages : Mood::Guards);
    }

    if (New == kLiesWithMark || New == Phase::Over)
    {
        ShowParts(kWholeParts, false);
        ShowParts(kBrokenParts, true);
    }

    ThinkAnew();
}

bool CActorGretel::TakeHit(DamageInfo& Hit, DamageResult& Result, int32_t Ball)
{
    static constexpr float kAfterFirst = 0.6f; // of its life, when it gets up again
    static constexpr float kAfterLast = 0.2f;

    if (MeetsNothingSoft(Hit, Result))
    {
        return HasGuardUp();
    }

    if (!CActorHuman::TakeHit(Hit, Result, Ball))
    {
        return false;
    }

    const CActor* const pAttacker = Find(Hit.m_Attacker);
    const CActor* const pMaster = pAttacker != nullptr ? pAttacker->GetMaster() : nullptr;
    const bool IsPlayers = pMaster != nullptr && (pMaster->GetKind() & Kind_Player) != 0;

    // Whoever else strikes it cannot end a part of the fight.
    if (GetPhase() == kFights && GetLifeShare() <= kShareOfRage)
    {
        if (IsPlayers)
        {
            FallToMark(Result, GetHabits().m_BlowsToFall, kAfterFirst);
        }

        GetNumbers().SetLife(GetPartOfLife(kShareOfRage));
    }
    else if (GetPhase() == kRages && IsPlayers && HasHitFlag(HitFlag::LifeKept))
    {
        FallToMark(Result, GetHabits().m_LaterMarks[0], kAfterLast);
    }

    return true;
}

bool CActorGretel::GetJumpHits(CAttacker::Hits& Hits, float Frame) const
{
    static constexpr int32_t kHead = 53;

    const auto IsIn = [Frame](float From, float To) { return Frame >= From && Frame <= To; };

    EnemyHit Row;
    Row.m_Flags = DamageFlag_ThrowsFar | DamageFlag_SparesGuard;
    Row.m_Life = 10;
    Row.m_Guard = 100;
    Row.m_ThrowForce = 1.0f;
    Row.m_Bonus = 1.0f;
    Row.m_FirstPart = kHead;
    Hits = {};

    // On the way down, and then on the ground.
    if (IsIn(98.0f, 120.0f) || IsIn(122.0f, 126.0f))
    {
        Row.m_Radius = 2.1f;
        Row.m_Offset = { -0.3f, -0.5f, -1.2f };
        Hits[0] = Row;

        return true;
    }

    if (IsIn(130.0f, 140.0f))
    {
        Row.m_Radius = 4.0f;
        Row.m_Offset = { -0.5f, -0.8f, 1.4f };
        Hits[0] = Row;

        return true;
    }

    return false;
}

bool CActorGretel::GetAttackHits(CAttacker::Hits& Hits, MotionNumber Motion, float Frame) const
{
    static constexpr auto kThrust = static_cast<MotionNumber>(12);
    static constexpr auto kStrong = static_cast<MotionNumber>(13);
    static constexpr auto kJump = static_cast<MotionNumber>(14);
    static constexpr int32_t kElbow = 52;

    if (Motion == kJump && m_bIsJumping)
    {
        return GetJumpHits(Hits, Frame);
    }

    if (!CActorHansel::GetAttackHits(Hits, Motion, Frame))
    {
        return false;
    }

    // What is different from the others: more of its blows throw whom they meet.
    if (Motion == kThrust && GetMood() == Mood::Rages)
    {
        for (EnemyHit& Hit : Hits)
        {
            Hit.m_Flags = (Hit.m_Flags & ~DamageFlag_Heavy) | DamageFlag_ThrowsFar;
        }
    }
    else if (Motion == kStrong && (Hits[0].m_Flags & DamageFlag_Heavy) != 0)
    {
        Hits[0].m_Flags = (Hits[0].m_Flags & ~DamageFlag_Heavy) | DamageFlag_Middle | DamageFlag_Throws;
    }
    else if (Motion == ToNumber(HanselMotion::Spin))
    {
        Hits[0].m_FirstPart = kElbow;
        Hits[0].m_Radius = 2.0f;
        Hits[0].m_Offset = { 0.0f, 0.2f, -0.8f };
    }

    return true;
}

bool CActorGretel::GetAttackTrails(CAttacker::Trails& Trails, MotionNumber Motion) const
{
    static constexpr uint32_t kSpin = 526;

    if (Motion != ToNumber(HanselMotion::Spin))
    {
        return CActorHansel::GetAttackTrails(Trails, Motion);
    }

    Trails = {};
    Trails[0].m_Effect = kSpin;
    Trails[0].m_LastPart = 1;

    return true;
}
