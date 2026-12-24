#include "game/CActorSmallman.h"

#include <iterator>

#include "game/BattleSense.h"
#include "game/CStateBattle_Smallman.h"
#include "game/GameRandom.h"
#include "game/DamageInfo.h"

static constexpr CParamSetForVehicle::Distances kReachesOfThrower = {
    .m_AttackReach = 2.0f, .m_Roll_maybe = 15.0f, .m_Dash = 25.0f, .m_Far = 50.0f
};

CActorSmallman::CActorSmallman(const CParamSetForVehicle::Distances& Reaches)
    : CActorShade({ .m_WaistHeight = 0.8f,
                    .m_Radius = 0.5f,
                    .m_HitRadius = 0.5f,
                    .m_Weight = 25.0f,
                    .m_Distances = Reaches,
                    .m_NearDistance = 2.5f })
{}

bool CActorSmallman::IsBlowOfThrower(MotionNumber Motion, float Frame, float From, float To) noexcept
{
    return Motion == MotionNumber::BlowOfThrower && Frame >= From && Frame <= To;
}

// ---- the sword -------------------------------------------------------------------------------------------------------------------------

CActorSmallmanSword::CActorSmallmanSword(void) : CActorSmallman({ .m_AttackReach = 2.0f, .m_Roll_maybe = 4.0f, .m_Far = 40.0f })
{}

void CActorSmallmanSword::StartBattle(CStateMachine<CActorVehicle>& Wishes)
{
    Wishes.Change<CStateBattle_SMS>(GetStart());
}

bool CActorSmallmanSword::GetAttackHits(CAttacker::Hits& Hits, MotionNumber Motion, float Frame) const
{
    static constexpr int32_t kGrip = 0;
    static constexpr int32_t kEnd = 1;
    static constexpr int32_t kBalls = 2;
    static constexpr uint32_t kLight = DamageFlag_Unknown200;
    static constexpr uint32_t kMiddle = DamageFlag_Middle | DamageFlag_Unknown200;

    const auto IsIn = [Frame](float From, float To) { return Frame >= From && Frame <= To; };
    EnemyHit& Hit = Hits[0];
    Hit = MakeHit(kGrip, kEnd, kBalls);
    Hit.m_Flags = kLight;

    switch (static_cast<int32_t>(Motion) - static_cast<int32_t>(MotionNumber::FirstAttack))
    {
    case 0:
        return IsIn(53.0f, 58.0f);

    case 1:
        return IsIn(45.0f, 52.0f);

    case 2:
        Hit.m_Flags = kMiddle;
        Hit.m_Bonus = GameRandom::GetFloat(0.3f, 0.75f);

        return IsIn(43.0f, 50.0f);

    case 3:
        Hit.m_Flags = kMiddle;
        Hit.m_Bonus = GameRandom::GetFloat(0.3f, 0.75f);

        return IsIn(40.0f, 44.0f);

    case 4:
        if (IsIn(46.0f, 54.0f))
        {
            return true;
        }

        Hit.m_Flags = kMiddle;
        Hit.m_Bonus = GameRandom::GetFloat(0.5f, 0.75f);

        return IsIn(65.0f, 72.0f);

    case 5:
        Hit.m_Flags = DamageFlag_Unknown200 | DamageFlag_ThrowsFar | DamageFlag_Heavy;

        return IsIn(91.0f, 98.0f);

    default:
        return false;
    }
}

// ---- the hands -------------------------------------------------------------------------------------------------------------------------

CActorSmallmanGrapple::CActorSmallmanGrapple(void) : CActorSmallman({ .m_AttackReach = 3.0f, .m_Roll_maybe = 6.0f, .m_Far = 40.0f })
{}

void CActorSmallmanGrapple::StartBattle(CStateMachine<CActorVehicle>& Wishes)
{
    Wishes.Change<CStateBattle_SMG>(GetStart());
}

bool CActorSmallmanGrapple::GetAttackHits(CAttacker::Hits& Hits, MotionNumber Motion, float Frame) const
{
    /** @brief One ball at a place of the model, between two frames of the motion. */
    struct Blow
    {
        float m_From;
        float m_To;
        int32_t m_Part;
        float m_Radius;
        uint32_t m_Flags;
        Range m_Bonus;
    };

    static constexpr uint32_t kLight = DamageFlag_Unknown200;
    static constexpr uint32_t kMiddle = DamageFlag_Middle | DamageFlag_Unknown200;
    static constexpr Blow kBlows[] = {
        { 40.0f, 49.0f, 0, 0.5f, kLight, { 0.0f, 0.0f } },     { 38.0f, 48.0f, 2, 0.5f, kLight, { 0.0f, 0.0f } },
        { 45.0f, 50.0f, 4, 0.5f, kMiddle, { 0.3f, 0.75f } },   { 41.0f, 46.0f, 5, 0.7f, kMiddle, { 0.3f, 0.75f } },
        { 35.0f, 42.0f, 4, 0.5f, kMiddle, { 0.5f, 0.85f } },   { 42.0f, 49.0f, 4, 0.5f, kMiddle, { 0.7f, 0.9f } },
    };

    const int32_t Number = static_cast<int32_t>(Motion) - static_cast<int32_t>(MotionNumber::FirstAttack);

    if (Number < 0 || Number >= static_cast<int32_t>(std::size(kBlows)))
    {
        return false;
    }

    const Blow& Now = kBlows[Number];
    Hits[0] = MakeHit(Now.m_Part, Now.m_Part, 1);
    Hits[0].m_Flags = Now.m_Flags;
    Hits[0].m_Radius = Now.m_Radius;
    Hits[0].m_Bonus = Now.m_Bonus.Draw();

    return Frame >= Now.m_From && Frame <= Now.m_To;
}

// ---- the bow ---------------------------------------------------------------------------------------------------------------------------

CActorSmallmanArcher::CActorSmallmanArcher(void) : CActorSmallman(kReachesOfThrower)
{}

void CActorSmallmanArcher::StartBattle(CStateMachine<CActorVehicle>& Wishes)
{
    Wishes.Change<CStateBattle_Thrower>(GetStart());
}

const char* CActorSmallmanArcher::GetOwnMotionName(MotionNumber Number) const noexcept
{
    return Number == MotionNumber::BlowOfThrower ? "_at_throwattack_01" : nullptr;
}

bool CActorSmallmanArcher::GetAttackHits(CAttacker::Hits& Hits, MotionNumber Motion, float Frame) const
{
    static constexpr int32_t kWeapon = 50;

    Hits[0] = MakeHit(kWeapon, EnemyHit::kNoPart, 1);
    Hits[0].m_Flags = DamageFlag_Unknown200;
    Hits[0].m_Radius = 0.5f;

    return IsBlowOfThrower(Motion, Frame, 45.0f, 58.0f);
}

// ---- the magic -------------------------------------------------------------------------------------------------------------------------

CActorSmallmanMagic::CActorSmallmanMagic(void) : CActorSmallman(kReachesOfThrower)
{}

void CActorSmallmanMagic::StartBattle(CStateMachine<CActorVehicle>& Wishes)
{
    Wishes.Change<CStateBattle_Thrower>(GetStart());
}

const char* CActorSmallmanMagic::GetOwnMotionName(MotionNumber Number) const noexcept
{
    return Number == MotionNumber::BlowOfThrower ? "_at_magicattack_01" : nullptr;
}

bool CActorSmallmanMagic::GetAttackHits(CAttacker::Hits& Hits, MotionNumber Motion, float Frame) const
{
    Hits[0] = MakeHit(EnemyHit::kNoPart, EnemyHit::kNoPart, 1);
    Hits[0].m_Flags = DamageFlag_Unknown200 | DamageFlag_Heavy;
    Hits[0].m_Radius = 0.5f;

    return IsBlowOfThrower(Motion, Frame, 46.0f, 60.0f);
}

bool CActorSmallmanSword::GetAttackTrails(CAttacker::Trails& Trails, MotionNumber Motion) const
{
    static constexpr CAttacker::TrailOfMotion kRows[] = {
        { 12, { 227, 0, 1, 43.0f, 50.0f } },
        { 13, { 227, 0, 1, 39.0f, 44.0f } },
        { 14, { 227, 0, 1, 46.0f, 54.0f } },
        { 14, { 227, 0, 1, 65.0f, 72.0f } },
        { 15, { 227, 0, 1, 91.0f, 98.0f } },
    };

    return CAttacker::FindTrails(kRows, static_cast<int32_t>(Motion), Trails);
}

/** @brief 0x14022E520 (run in an emulator): that of the blow for whoever is next to one who throws. */
static bool GetTrailOfThrower(CAttacker::Trails& Trails, CActorVehicle::MotionNumber Motion)
{
    static constexpr CAttacker::TrailOfMotion kRows[] = {
        { static_cast<int32_t>(CActorVehicle::MotionNumber::BlowOfThrower), { 227, 0, 1, 91.0f, 98.0f } },
    };

    return CAttacker::FindTrails(kRows, static_cast<int32_t>(Motion), Trails);
}

bool CActorSmallmanArcher::GetAttackTrails(CAttacker::Trails& Trails, MotionNumber Motion) const { return GetTrailOfThrower(Trails, Motion); }

bool CActorSmallmanMagic::GetAttackTrails(CAttacker::Trails& Trails, MotionNumber Motion) const { return GetTrailOfThrower(Trails, Motion); }
