#pragma once

#include <array>
#include <cstdint>

#include "game/EnemyParam.h"
#include "game/ParameterSet.h"

/**
 * @brief The numbers of an enemy. Class name from RTTI (vtable 0x140AE65A8). Not built: what makes them better or worse for a while
 * (0x1402A5770).
 */
class CParamSetForVehicle : public Param::ParameterSetAccessor
{
public:
    /** @brief 0x1402A6600 (read). @param FillUp also makes life, guard and endurance full, and takes the level. */
    void Set(const EnemyParam& Source, bool FillUp) noexcept;

    /** @brief From how near an enemy does what; metres. Its class sets them when it is made. +0x5C to +0x68. */
    struct Distances
    {
        float m_AttackReach = 0.0f;
        float m_Roll_maybe = 0.0f; // of the large shade: an attack from further away; of one that throws: nearer it does not come
        float m_Dash = 0.0f;       // of one that throws: as far as that
        float m_Far = 0.0f; // whoever is further away does not matter
    };

    void SetDistances(const Distances& New) noexcept { m_Distances = New; }

    /** @brief 0x1402A5F20, 0x1402A5EA0 and 0x1402A5CA0 (read). */
    float GetAttackReach(void) const noexcept { return m_Distances.m_AttackReach; }
    float GetRollDistance(void) const noexcept { return m_Distances.m_Roll_maybe; }
    float GetFarDistance(void) const noexcept { return m_Distances.m_Far; }

    /** @brief 0x140197F90 (read). */
    float GetDashDistance(void) const noexcept { return m_Distances.m_Dash; }

    /** @brief What whoever beats it gets. 0x1402A5CC0 and 0x1402A5E60 (read). */
    int32_t GetExperience(void) const noexcept { return m_Experience; }
    int32_t GetMagicOfDeath(void) const noexcept { return m_MagicOfDeath; }

    int32_t GetMagicAttack_maybe(void) const override { return Get(Value::MagicAttack); }
    int32_t GetAttack(void) const override { return Get(Value::Attack); }
    int32_t GetGuardAttack(void) const override { return Get(Value::GuardAttack); }
    int32_t GetEnduranceAttack(void) const override { return Get(Value::EnduranceAttack); }
    int32_t GetDefence(void) const override { return Get(Value::Defence); }
    int32_t GetMagicDefence_maybe(void) const override { return Get(Value::MagicDefence); }

    int32_t GetLevel(void) const override { return m_Level; }
    int32_t GetLife(void) const override { return m_Life; }
    int32_t GetGuard(void) const override { return m_Guard; }
    int32_t GetEndurance(void) const override { return m_Endurance; }
    int32_t GetMaxLife(void) const override { return Get(Value::Life); }
    int32_t GetMaxGuard(void) const override { return Get(Value::Guard); }
    int32_t GetMaxEndurance(void) const override { return Get(Value::Endurance); }

    void SetLife(int32_t New) override;
    void SetGuard(int32_t New) override;
    void SetEndurance(int32_t New) override;
    void SetMaxLife(int32_t New) override;
    void SetMaxGuard(int32_t New) override;
    void SetMaxEndurance(int32_t New) override;

private:
    /** @brief The places from +0x10 on, by which retail asks for them (0x1402A5CD0, read). */
    enum class Value : uint8_t
    {
        Life,
        Guard,
        Endurance,
        MagicAttack,
        Attack,
        GuardAttack,
        EnduranceAttack,
        Defence,
        MagicDefence,
        Count,
    };

    int32_t Get(Value Which) const noexcept { return m_Values[static_cast<size_t>(Which)]; }
    int32_t& At(Value Which) noexcept { return m_Values[static_cast<size_t>(Which)]; }

    std::array<int32_t, static_cast<size_t>(Value::Count)> m_Values = {}; // +0x10
    Distances m_Distances;                                                // +0x5C
    int32_t m_Level = 0;                                                  // +0x2E8
    int32_t m_Life = 0;                                                   // +0x2EC
    int32_t m_Guard = 0;                                                  // +0x2F0
    int32_t m_Endurance = 0;                                              // +0x2F4
    int32_t m_Experience = 0;                                             // +0x2F8
    int32_t m_MagicOfDeath = 0;                                           // +0x2FC
};
