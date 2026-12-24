#pragma once

#include "game/CActorModelBase.h"
#include "game/ParameterSet.h"

/**
 * @brief An actor with a life: the player, those who go along, and enemies. Class name from RTTI (its functions at 0x140ADE3A8). Built so
 * far: what a hit does to its numbers.
 */
class CActorBodyBase : public CActorModelBase
{
public:
    using CActorModelBase::CActorModelBase;

    /** @brief Its numbers, which somebody else keeps; null for none, and then nothing hurts it. +0x14350. */
    void SetParameters(Param::ParameterSetAccessor* pParameters) noexcept { m_pParameters = pParameters; }
    Param::ParameterSetAccessor* GetParameters(void) const noexcept { return m_pParameters; }

    /** @brief 241: always. */
    bool HasRimLight(void) const noexcept override { return true; }

    /** @brief 68: 0x1400FC0B0 (read). */
    bool IsAlive(void) const noexcept override
    {
        return m_pParameters == nullptr || m_pParameters->Is(Param::ParameterSetAccessor::Flag_Alive);
    }

    /** @brief 6: 0x1400FCE50 (read): it stands on the floor below. */
    void ResetStatus(void) noexcept override;

    /** @brief 298: whether its guard is up against somebody who stands that way. 0x14005E910 (read). */
    virtual bool IsGuarding(const tp::K_MATH::CVector& /*Way*/) const noexcept { return false; }

protected:
    /** @brief 171: 0x1400FC610 and 0x1400FBCC0 (read), but for fire, poison and the like, and for hits that give life back. */
    bool TakeHit(DamageInfo& Hit, DamageResult& Result, int32_t Ball) override;

    /** @brief 174: a hit was the last one. The numbers say so already. */
    virtual void OnDeath(void) {}

private:
    Param::ParameterSetAccessor* m_pParameters = nullptr;
};
