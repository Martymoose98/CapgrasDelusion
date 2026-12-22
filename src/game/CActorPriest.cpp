#include "game/CActorPriest.h"

#include "capgras/Log.h"

CActorPriest::CActorPriest(void)
    : CActorShade({ .m_WaistHeight = 0.9f,
                    .m_Radius = 0.7f,
                    .m_HitRadius = 1.0f,
                    .m_Weight = 40.0f,
                    .m_Distances = { .m_AttackReach = 3.0f, .m_Roll_maybe = 6.0f, .m_Dash = 12.0f, .m_Far = 50.0f } })
{}

const char* CActorPriest::GetOwnMotionName(MotionNumber Number) const noexcept
{
    switch (Number)
    {
    case MotionNumber::FallFromFront:
    case MotionNumber::FallFromBehind:
        return "_dm_damageL^f^gnd_01";

    case MotionNumber::Die:
    case MotionNumber::DieOther:
        return "_dm_damageL^f^die_01";

    default:
        return nullptr;
    }
}

void CActorPriest::StartBattle(CStateMachine<CActorVehicle>& /*Wishes*/)
{
    capgras::NotBuilt(0x1402246F0, "what the priest of the shades does by itself (CStateBattle_FMP): it stands until it is hit");
    StandIdly();
}
