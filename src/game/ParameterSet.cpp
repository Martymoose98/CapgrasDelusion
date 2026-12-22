#include "game/ParameterSet.h"

#include <algorithm>
#include <cmath>

#include "game/GameRandom.h"
#include "game/PlayerSpec.h"

namespace Param
{

static constexpr float kCrushingPart = 1.5f; // of the full number: 0x140AC7348

int32_t CalcDamage(int32_t Attack, int32_t Defence, const DamageInfo& Hit) noexcept
{
    static constexpr float kPercent = 100.0f;
    static constexpr float kChance = 0.1f;                    // of the attack
    static constexpr float kPartOfGreatest = 0.000030518509f; // 1 / GameRandom::kGreatest

    // What is left of the attack for every percent of it that the defence is worth.
    static constexpr float kLight = 0.98400003f;
    static constexpr float kMiddle = 0.98699999f;
    static constexpr float kHeavy = 0.99000001f;
    static constexpr float kThrown = 0.98000002f;
    static constexpr float kFullForce = 0.0099999998f;

    float Rate = kLight;

    if (Hit.Has(DamageFlag_Throws | DamageFlag_ThrowsFar))
    {
        const float Force = std::min(1.0f, Hit.m_ThrowForce);
        Rate = Force * Force * kFullForce + kThrown;
    }
    else if (Hit.Has(DamageFlag_Heavy))
    {
        Rate = kHeavy;
    }
    else if (Hit.Has(DamageFlag_Middle))
    {
        Rate = kMiddle;
    }

    const float Full = static_cast<float>(Attack);
    const auto Steps = static_cast<int32_t>(static_cast<float>(Defence) / Full * kPercent);
    float Left = Full;

    // Retail multiplies step by step, too, and so its rounding is the same.
    for (int32_t Step = 0; Step < Steps; ++Step)
    {
        Left *= Rate;
    }

    const float Bonus = std::min(1.0f, Hit.m_Bonus);
    const float Less = static_cast<float>(GameRandom::Get()) * kChance * kPartOfGreatest * Full;
    const float More = Bonus * Bonus * kChance * static_cast<float>(GameRandom::Get()) * kPartOfGreatest * Full;

    return static_cast<int32_t>(static_cast<float>(static_cast<int32_t>(Left)) - Less) + static_cast<int32_t>(More);
}

void ParameterSetAccessor::SetFlag(Flag Which, bool Value) noexcept
{
    m_Flags = static_cast<uint16_t>(Value ? m_Flags | Which : m_Flags & ~Which);
}

bool ParameterSetAccessor::IgnoresHit(DamageResult& Result) const noexcept
{
    if (Is(Flag_Invulnerable))
    {
        Result.m_Flags = DamageResult_Invulnerable | DamageResult_None; // whatever was written there before
        return true;
    }

    return false;
}

int32_t ParameterSetAccessor::DamageLife(int32_t Attack, uint32_t HitFlags, bool IsGuarded, DamageResult& Result)
{
    if (IgnoresHit(Result))
    {
        return 0;
    }

    const DamageInfo* const pHit = Result.m_pHit;
    int32_t Damage = 0;
    int32_t Least = 0;

    if (!IsGuarded)
    {
        Damage = Attack;

        if ((HitFlags & DamageFlag_NoDefence) == 0)
        {
            const int32_t Defence = (HitFlags & DamageFlag_Magic_maybe) != 0 ? GetMagicDefence_maybe() : GetDefence();
            Damage = std::max(Attack, 0);

            if (Damage > 0 && Defence >= 0 && pHit != nullptr)
            {
                Damage = CalcDamage(Damage, Defence, *pHit);
            }
        }

        Damage = std::max(Damage, 1);
        Result.m_Flags |= DamageResult_Life;

        if (pHit != nullptr)
        {
            Least = pHit->m_pLeast != nullptr ? pHit->m_pLeast->m_Life : pHit->m_LeastLife;
        }
    }

    const float LifeRate = pHit != nullptr && pHit->m_pRates != nullptr ? pHit->m_pRates->m_Life : 1.0f;
    const int32_t Before = GetLife();
    int32_t Lost = std::max(static_cast<int32_t>(static_cast<float>(Damage) * m_LifeRate * LifeRate), Least);

    if (Is(Flag_LosesOne))
    {
        Lost = std::min(Lost, 1);
    }

    if (!Is(Flag_KeepsLife))
    {
        SetLife(std::max(Before - Lost, 0));

        if (Before > 0 && GetLife() <= 0)
        {
            if (Is(Flag_NeverDies))
            {
                SetLife(1);
                Result.m_Flags |= DamageResult_LifeKept;
            }
            else
            {
                SetLife(0);
                SetFlag(Flag_Alive, false);
                Result.m_Flags |= DamageResult_Dead;

                if (static_cast<float>(Lost) >= static_cast<float>(GetMaxLife()) * kCrushingPart)
                {
                    Result.m_Flags |= DamageResult_Crushed;
                }
            }
        }
    }

    Result.m_Life = Lost;
    Result.m_LostLife = Before - GetLife();

    return Result.m_LostLife;
}

int32_t ParameterSetAccessor::DamageGuard(int32_t Attack, uint32_t HitFlags, DamageResult& Result)
{
    if (IgnoresHit(Result))
    {
        return 0;
    }

    if ((HitFlags & DamageFlag_SparesGuard) != 0)
    {
        Result.m_Flags |= DamageResult_GuardSpared;
        return 0;
    }

    const LeastDamage* const pLeast = Result.m_pHit != nullptr ? Result.m_pHit->m_pLeast : nullptr;
    const int32_t Lost = std::max({ Attack, pLeast != nullptr ? pLeast->m_Guard : 0, 1 });
    const bool GoesThrough = static_cast<float>(Lost) >= static_cast<float>(GetMaxGuard()) * kCrushingPart;
    const int32_t Before = GetGuard();
    bool IsHeld = Is(Flag_KeepsGuard);

    if (!IsHeld)
    {
        SetGuard(std::max(Before - Lost, 0));

        if (!GoesThrough)
        {
            const int32_t From = static_cast<int32_t>(std::lround(GetGuardStepFrom()));
            const int32_t To = static_cast<int32_t>(std::lround(GetGuardStepTo()));

            if (From > 0 && To > 0 && To <= From && From <= Before && GetGuard() < To)
            {
                SetGuard(To);
            }
        }

        IsHeld = GetGuard() > 0;
    }

    int32_t After = GetGuard();

    if (IsHeld)
    {
        Result.m_Flags |= DamageResult_GuardHeld;
    }
    else if (Is(Flag_NeverLosesGuard))
    {
        SetGuard(1);
        Result.m_Flags |= DamageResult_GuardKept | DamageResult_GuardHeld;
        After = GetGuard();
    }
    else
    {
        // What was lost is counted before it fills up again.
        if (Is(Flag_RefillsGuard))
        {
            SetGuard(GetMaxGuard());
        }

        Result.m_Flags |= DamageResult_GuardEmpty | (GoesThrough ? DamageResult_GuardThrough : 0u);
    }

    Result.m_LostGuard = Before - After;
    Result.m_Guard = Lost;

    return Result.m_LostGuard;
}

int32_t ParameterSetAccessor::DamageEndurance(int32_t Attack, DamageResult& Result)
{
    if (IgnoresHit(Result))
    {
        return 0;
    }

    const LeastDamage* const pLeast = Result.m_pHit != nullptr ? Result.m_pHit->m_pLeast : nullptr;
    const int32_t Lost = std::max({ Attack, pLeast != nullptr ? pLeast->m_Endurance : 0, 1 });
    const int32_t Before = GetEndurance();
    int32_t After = Before;

    if (!Is(Flag_KeepsEndurance))
    {
        SetEndurance(std::max(Before - Lost, 0));
        After = GetEndurance();

        if (Before > 0 && After <= 0)
        {
            if (Is(Flag_NeverStaggers))
            {
                SetEndurance(1);
                Result.m_Flags |= DamageResult_EnduranceKept;
                After = GetEndurance();
            }
            else
            {
                SetEndurance(GetMaxEndurance());
                Result.m_Flags |= DamageResult_Staggers;
            }
        }
    }

    Result.m_LostEndurance = Before - After;
    Result.m_Endurance = Lost;

    return Result.m_LostEndurance;
}

bool TakeDamage(ParameterSetAccessor& Whose, const DamageInfo& Hit, bool IsGuarding, DamageResult& Result)
{
    if (Hit.m_Life <= 0 && Hit.m_Guard <= 0 && Hit.m_Endurance <= 0)
    {
        Result.m_Flags |= DamageResult_NoStrength | DamageResult_None;
        return false;
    }

    bool IsGuarded = false;

    if (IsGuarding)
    {
        Whose.DamageGuard(Hit.m_Guard, Hit.m_Flags, Result);

        if (Result.Has(DamageResult_GuardHeld))
        {
            IsGuarded = true;
            Result.m_Flags &= ~DamageResult_Life;
        }
        else if (Result.Has(DamageResult_GuardEmpty))
        {
            IsGuarded = !Result.Has(DamageResult_GuardThrough);
        }
    }

    Whose.DamageLife(Hit.m_Life, Hit.m_Flags, IsGuarded, Result);

    if (!IsGuarded)
    {
        Whose.DamageEndurance(Hit.m_Endurance, Result);
    }

    return true;
}

} // namespace Param
