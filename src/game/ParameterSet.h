#pragma once

#include <cstdint>

#include "game/DamageInfo.h"

namespace Param
{

/**
 * @brief How strong a hit is against a defence, with some chance: 0x14016B5E0 (read).
 * @param Attack above 0
 * @param Defence not below 0
 */
int32_t CalcDamage(int32_t Attack, int32_t Defence, const DamageInfo& Hit) noexcept;

/**
 * @brief Life, guard, endurance, and what stands against a hit. Class name from RTTI (vtable 0x140AE64C0, 26 functions, all but five left
 * to those below it). The functions' names are ours; the number behind each is its place in the vtable.
 */
class ParameterSetAccessor
{
public:
    /** @brief +0x08. The names are ours. */
    enum Flag : uint16_t
    {
        Flag_Alive = 0x1,
        Flag_Unknown2 = 0x2,
        Flag_RefillsGuard = 0x4, // as soon as it is empty
        Flag_Invulnerable = 0x8,
        Flag_KeepsLife = 0x10,       // it does not go down
        Flag_NeverDies = 0x20,       // it keeps 1
        Flag_KeepsGuard = 0x40,      //
        Flag_NeverLosesGuard = 0x80, //
        Flag_KeepsEndurance = 0x100, //
        Flag_NeverStaggers = 0x200,  //
        Flag_LosesOne = 0x400,       // whatever hits it, at most 1 goes
    };

    ParameterSetAccessor(void) = default;
    virtual ~ParameterSetAccessor(void) = default;

    ParameterSetAccessor(const ParameterSetAccessor&) = delete;
    ParameterSetAccessor& operator=(const ParameterSetAccessor&) = delete;

    // 3 to 8: what its own blows are worth, and what stands against those of others.
    virtual int32_t GetMagicAttack_maybe(void) const = 0;
    virtual int32_t GetAttack(void) const = 0;
    virtual int32_t GetGuardAttack(void) const = 0;     // against a guard
    virtual int32_t GetEnduranceAttack(void) const = 0; // against endurance
    virtual int32_t GetDefence(void) const = 0;
    virtual int32_t GetMagicDefence_maybe(void) const = 0;

    // 11 to 23.
    virtual int32_t GetLevel(void) const = 0;
    virtual int32_t GetLife(void) const = 0;
    virtual int32_t GetGuard(void) const = 0;
    virtual int32_t GetEndurance(void) const = 0;
    virtual int32_t GetMaxLife(void) const = 0;
    virtual int32_t GetMaxGuard(void) const = 0;
    virtual int32_t GetMaxEndurance(void) const = 0;

    /** @brief All from 0 to the full number. */
    virtual void SetLife(int32_t Value) = 0;
    virtual void SetGuard(int32_t Value) = 0;
    virtual void SetEndurance(int32_t Value) = 0;

    virtual void SetMaxLife(int32_t Value) = 0;
    virtual void SetMaxGuard(int32_t Value) = 0;
    virtual void SetMaxEndurance(int32_t Value) = 0;

    /** @brief 24 and 25: a hit that takes the guard from above the first to below the second leaves the second. 0 for none. */
    virtual float GetGuardStepFrom(void) const { return 0.0f; }
    virtual float GetGuardStepTo(void) const { return 0.0f; }

    bool Is(Flag Which) const noexcept { return (m_Flags & Which) != 0; }
    void SetFlag(Flag Which, bool Value) noexcept;

    /** @brief A factor on all life that it loses. +0x0C. */
    float GetLifeRate(void) const noexcept { return m_LifeRate; }
    void SetLifeRate(float Value) noexcept { m_LifeRate = Value; }

    // What a hit does. Each answers how much has gone, and writes that and what came of it into Result, whose hit is the one meant.

    /** @brief 0x14016BB00 (read). @param IsGuarded nothing but the least that the hit takes goes. */
    int32_t DamageLife(int32_t Attack, uint32_t HitFlags, bool IsGuarded, DamageResult& Result);

    /** @brief 0x14016B900 (read). */
    int32_t DamageGuard(int32_t Attack, uint32_t HitFlags, DamageResult& Result);

    /** @brief 0x14016B7D0 (read). */
    int32_t DamageEndurance(int32_t Attack, DamageResult& Result);

private:
    bool IgnoresHit(DamageResult& Result) const noexcept;

    uint16_t m_Flags = Flag_Alive | Flag_Unknown2 | Flag_RefillsGuard; // 0x14016BCE0 (read)
    float m_LifeRate = 1.0f;
};

/**
 * @brief All that a hit does to somebody with these numbers: guard, then life, then endurance. Slot 295 of the actors, 0x1400FBCC0 (read).
 * @param IsGuarding whether the guard is up on the side from which the hit comes: slot 298
 * @return false when there is nothing to do
 */
bool TakeDamage(ParameterSetAccessor& Whose, const DamageInfo& Hit, bool IsGuarding, DamageResult& Result);

} // namespace Param
