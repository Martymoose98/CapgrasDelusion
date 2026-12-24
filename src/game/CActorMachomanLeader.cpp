#include "game/CActorMachomanLeader.h"

#include "game/CStateBattle.h"
#include "game/DamageInfo.h"
#include "game/GameRandom.h"

CActorMachomanLeader::CActorMachomanLeader(void)
    : CActorShade({ .m_WaistHeight = 1.3f,
                    .m_Radius = 1.0f,
                    .m_HitRadius = 1.0f,
                    .m_Weight = 100.0f,
                    .m_Distances = { .m_AttackReach = 4.0f, .m_Roll_maybe = 8.0f, .m_Dash = 10.0f, .m_Far = 40.0f },
                    .m_Bulk = Bulk::Middle,
                    .m_NearDistance = 3.0f })
{}

void CActorMachomanLeader::StartBattle(CStateMachine<CActorVehicle>& Wishes)
{
    Wishes.Change<CStateBattle_MML>(GetStart());
}

bool CActorMachomanLeader::GetAttackHits(CAttacker::Hits& Hits, MotionNumber Motion, float Frame) const
{
    static constexpr int32_t kGrip = 0; // of its weapon, and
    static constexpr int32_t kEnd = 1;
    static constexpr int32_t kBody = 200; // the places of the last two are named by their numbers only
    static constexpr int32_t kOther = 300;
    static constexpr int32_t kBalls = 3;
    static constexpr uint32_t kMiddle = DamageFlag_Middle | DamageFlag_Unknown200;

    const auto IsIn = [Frame](float From, float To) { return Frame >= From && Frame <= To; };
    EnemyHit& Hit = Hits[0];
    Hit = MakeHit(kGrip, kEnd, kBalls);

    const auto Strengthen = [&Hit](float Factor) { Hit.m_Life = static_cast<int32_t>(static_cast<float>(Hit.m_Life) * Factor); };

    switch (static_cast<int32_t>(Motion) - static_cast<int32_t>(MotionNumber::FirstAttack))
    {
    case 0:
        Hit.m_Flags = kMiddle;

        return IsIn(120.0f, 130.0f);

    case 1:
        Hit.m_Flags = kMiddle;
        Hit.m_FirstPart = kOther;

        return IsIn(83.0f, 104.0f);

    case 2:
        Hit.m_Flags = kMiddle;

        return IsIn(83.6f, 105.0f);

    case 3:
        if (IsIn(123.0f, 128.5f))
        {
            Hit.m_Flags = DamageFlag_Unknown200;
            Hit.m_FirstPart = kBody;
            Hit.m_LastPart = EnemyHit::kNoPart;
            Hit.m_BallCount = 1;
            Hit.m_Radius = 0.8f;
            Hit.m_Bonus = GameRandom::GetFloat(0.5f, 0.7f);

            return true;
        }

        Hit.m_Flags = kMiddle;

        return IsIn(167.0f, 174.0f);

    case 4: // while it runs into somebody, twice
    {
        static constexpr float kSecondRun = 100.0f;
        static constexpr float kPushOfSecond = 5.0f;

        Hit.m_Flags = DamageFlag_Heavy;
        Hit.m_FirstPart = EnemyHit::kNoPart;
        Hit.m_LastPart = EnemyHit::kNoPart;
        Hit.m_Radius = 1.5f;
        Hit.m_Bonus = Frame > kSecondRun ? kPushOfSecond : 0.0f;
        Hit.m_NewBlowAt = kSecondRun;
        Strengthen(1.2f);

        return IsIn(60.0f, 140.0f);
    }

    case 5:
        Hit.m_Flags = DamageFlag_ThrowsFar;
        Strengthen(1.5f);

        return IsIn(190.0f, 248.0f);

    default:
        return false;
    }
}

bool CActorMachomanLeader::GetAttackTrails(CAttacker::Trails& Trails, MotionNumber Motion) const
{
    static constexpr CAttacker::TrailOfMotion kRows[] = {
        { 10, { 227, 0, 1, 120.0f, 130.0f } },
        { 15, { 227, 0, 1, 180.0f, 280.0f } },
    };

    return CAttacker::FindTrails(kRows, static_cast<int32_t>(Motion), Trails);
}
