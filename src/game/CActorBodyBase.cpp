#include "game/CActorBodyBase.h"

#include "capgras/Log.h"

void CActorBodyBase::ResetStatus(void) noexcept
{
    if (IsInAir() && m_Floor.m_bHit && !IsFlying_maybe())
    {
        tp::K_MATH::CMatrix Place = GetMatrix();
        Place.SetColumn(tp::K_MATH::kTranslationColumn, m_Floor.m_Point);
        PlaceAt(Place, true);
    }

    m_RiseSpeed = 0.0f;
    DropWay();
}

bool CActorBodyBase::TakeHit(DamageInfo& Hit, DamageResult& Result, int32_t /*Ball*/)
{
    static constexpr uint32_t kDead = 0x8000;

    if (!IsAlive())
    {
        Result.m_Flags = kDead | DamageResult_None;
        return false;
    }

    if (m_pParameters == nullptr)
    {
        return false;
    }

    // Those of command 127 take a fifth, unless a state that is not known is on (+0x14D1); slot 119 says how much life electric ones take.
    if (Hit.IsOfCommand127() || (Hit.IsElectric() && Hit.m_Number != DamageInfo::kLastElectric))
    {
        capgras::NotBuilt(0x1400FC610, "hits with a measure of their own: electric ones, and those of the action command 127");
    }

    if (!Param::TakeDamage(*m_pParameters, Hit, IsGuarding(Hit.GetPush(*this) * -1.0f), Result))
    {
        return false;
    }

    if (Result.Has(DamageResult_Dead))
    {
        OnDeath();

        if (const CActor* const pAttacker = Find(Hit.m_Attacker); pAttacker != nullptr)
        {
            const CActor* const pStruckFor = pAttacker->GetMaster(); // null for a bullet whose shooter is gone

            if (CActor* const pMaster = pStruckFor != nullptr ? Find(pStruckFor->GetHandle()) : nullptr; pMaster != nullptr)
            {
                pMaster->HandleMessage({ ActorMessage::kKilled, this, Hit.IsOfCommand127() ? 1 : 0 });
            }
        }
    }

    if (Result.Has(DamageResult_Life) && Hit.Has(DamageFlag_Ailments | DamageFlag_Drains))
    {
        capgras::NotBuilt(0x1400FBEC0, "what a hit leaves behind, and life that goes over to the attacker");
    }

    return true;
}
