#include "game/CParamSetForVehicle.h"

#include <algorithm>

void CParamSetForVehicle::Set(const EnemyParam& Source, bool FillUp) noexcept
{
    At(Value::Life) = Source.m_Life;
    At(Value::Guard) = Source.m_Guard;
    At(Value::Endurance) = Source.m_Endurance;
    At(Value::MagicAttack) = Source.m_MagicAttack_maybe;
    At(Value::Attack) = Source.m_Attack;
    At(Value::GuardAttack) = Source.m_GuardAttack;
    At(Value::EnduranceAttack) = Source.m_EnduranceAttack;
    At(Value::Defence) = Source.m_Defence;
    At(Value::MagicDefence) = Source.m_MagicDefence_maybe;

    if (FillUp)
    {
        m_Level = Source.m_Level;
        m_Life = GetMaxLife();
        m_Guard = GetMaxGuard();
        m_Endurance = GetMaxEndurance();
    }

    m_Life = std::min(m_Life, Source.m_Life);
    m_Experience = Source.m_Experience;
    m_MagicOfDeath = Source.m_MagicOfDeath;
}

void CParamSetForVehicle::SetLife(int32_t New)
{
    m_Life = std::min(std::max(New, 0), GetMaxLife());
}

void CParamSetForVehicle::SetGuard(int32_t New)
{
    m_Guard = std::min(std::max(New, 0), GetMaxGuard());
}

void CParamSetForVehicle::SetEndurance(int32_t New)
{
    m_Endurance = std::min(std::max(New, 0), GetMaxEndurance());
}

void CParamSetForVehicle::SetMaxLife(int32_t New)
{
    At(Value::Life) = New;
    SetLife(m_Life);
}

void CParamSetForVehicle::SetMaxGuard(int32_t New)
{
    At(Value::Guard) = New;
    SetGuard(m_Guard);
}

void CParamSetForVehicle::SetMaxEndurance(int32_t New)
{
    At(Value::Endurance) = New;
    SetEndurance(m_Endurance);
}
