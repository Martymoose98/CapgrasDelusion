/** @brief What a hit does to people and shades: the part of CActorVehicle that has to do with it. */
#include <cmath>

#include "capgras/Log.h"
#include "game/CActorVehicle.h"
#include "game/DamageInfo.h"
#include "game/ScriptActors.h"
#include "game/StateMessages.h"

void CActorVehicle::RaiseHitFlags(const DamageInfo& Hit, const DamageResult& Result) noexcept
{
    const auto Raise = [this](bool Condition, HitFlag Flag) { m_HitFlags |= Condition ? static_cast<uint32_t>(Flag) : 0u; };

    if (Result.Has(DamageResult_Crushed) || Result.Has(DamageResult_LifeKept))
    {
        Raise(true, Result.Has(DamageResult_Crushed) ? HitFlag::Crushed : HitFlag::LifeKept);
    }

    if (Result.Has(DamageResult_GuardHeld))
    {
        Raise(true, HitFlag::GuardHeld);
    }
    else if (Result.Has(DamageResult_GuardEmpty))
    {
        Raise(true, HitFlag::GuardBroken);
    }
    else
    {
        Raise(Result.Has(DamageResult_Staggers), HitFlag::Staggers);
    }

    Raise(Hit.Has(DamageFlag_Throws), HitFlag::Thrown);
    Raise(!Hit.Has(DamageFlag_Throws) && Hit.Has(DamageFlag_ThrowsFar), HitFlag::ThrownFar);
    Raise(Hit.Has(DamageFlag_Heavy), HitFlag::Heavy);
    Raise(!Hit.Has(DamageFlag_Heavy) && Hit.Has(DamageFlag_Middle), HitFlag::Middle);
}

/** @brief A part of the full life, to the nearest whole number. */
static int32_t GetPartOfLife(const CActorBodyBase& Who, float Part) noexcept
{
    static constexpr float kHalf = 0.5f;

    return Who.GetParameters() != nullptr ? static_cast<int32_t>(static_cast<float>(Who.GetParameters()->GetMaxLife()) * Part + kHalf) : 0;
}

int32_t CActorVehicle::GetLifeToFlinch(void) const noexcept
{
    return GetPartOfLife(*this, 0.007f);
}

int32_t CActorVehicle::GetLifeToFall(void) const noexcept
{
    return GetPartOfLife(*this, 0.05f);
}

bool CActorVehicle::TakeHit(DamageInfo& Hit, DamageResult& Result, int32_t Ball)
{
    if (!CActorBodyBase::TakeHit(Hit, Result, Ball))
    {
        return false;
    }

    if (Result.Has(DamageResult_NoStrength))
    {
        return true;
    }

    RaiseHitFlags(Hit, Result);

    if (!IsAlive())
    {
        StateMessages::GetInstance().Send(StateMessage::kHurt, *this, *this, &Result);
    }
    else if (HasHitFlag(HitFlag::GuardHeld) || HasHitFlag(HitFlag::GuardBroken))
    {
        const int32_t Number = HasHitFlag(HitFlag::GuardHeld) ? StateMessage::kGuardHeld : StateMessage::kGuardBroken;
        StateMessages::GetInstance().Send(Number, *this, *this, &Result);
    }
    else if (Result.Has(DamageResult_Life))
    {
        StateMessages::GetInstance().Send(StateMessage::kHurt, *this, *this, &Result);

        if (HasHitFlag(HitFlag::Staggers))
        {
            StateMessages::GetInstance().Send(StateMessage::kStaggered, *this, *this, &Result);
        }
    }

    return true;
}

void CActorVehicle::OnDeath(void)
{
    ScriptActors::GetInstance().Forget(*this);
    m_bHasHitBall = false;
    SetSolid(false);
}

bool CActorVehicle::HasMotionEnded(void)
{
    return !GetMotion().IsCreated() || GetMotion().GetChannel(0)->HasEnded();
}

void CActorVehicle::Fade(float /*Opacity*/) noexcept
{
    capgras::NotBuilt(0x140158E20, "models that fade away: they are there until they are gone");
}
