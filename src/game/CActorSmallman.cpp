#include "game/CActorSmallman.h"

#include "game/CStateBattle.h"
#include "game/GameRandom.h"
#include "game/DamageInfo.h"

static constexpr CParamSetForVehicle::Distances kReachesOfThrower = {
    .m_AttackReach = 2.0f, .m_Roll_maybe = 15.0f, .m_Dash = 25.0f, .m_Far = 50.0f
};

CActorSmallman::CActorSmallman(const CParamSetForVehicle::Distances& Reaches)
    : CActorShade({ .m_WaistHeight = 0.8f, .m_Radius = 0.5f, .m_HitRadius = 0.5f, .m_Weight = 25.0f, .m_Distances = Reaches })
{}

bool CActorSmallman::IsBlowOfThrower(MotionNumber Motion, float Frame, float From, float To) noexcept
{
    return Motion == MotionNumber::BlowOfThrower && Frame >= From && Frame <= To;
}

// ---- the sword -------------------------------------------------------------------------------------------------------------------------

CActorSmallmanSword::CActorSmallmanSword(void) : CActorSmallman({ .m_AttackReach = 2.0f, .m_Far = 40.0f })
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
