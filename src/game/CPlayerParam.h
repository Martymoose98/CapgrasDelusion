#pragma once

#include <array>
#include <cstdint>

#include "game/GameSaveData.h"
#include "game/ParameterSet.h"
#include "game/StatusSpec.h"
#include "game/WeaponSpec.h"

/**
 * @brief The numbers of the player and of the two who fight with them. Class name from RTTI (vtable 0x140BA4088). There are three, from
 * 0x14122D2C0 on. Not built: what the words on weapons and magic add (0x1403C34A0 and those next to it); they add nothing here.
 */
class CPlayerParam : public Param::ParameterSetAccessor
{
public:
    static constexpr int32_t kLastLevel = 98; // counted from 0
    static constexpr int32_t kEndurance = 100;

    /** @param Who 0 for the player @param Save keeps life, magic, level and experience, and has to last */
    CPlayerParam(int32_t Who, GameSaveData& Save) noexcept;

    /** @brief One of the three, on the game as it goes on. */
    static CPlayerParam& Get(int32_t Who) noexcept;

    /** @brief Those of whoever is played: the player's, but for the time in which the hands move one who goes along. The second is ours. */
    static CPlayerParam& GetPlayed(void) noexcept { return Get(s_Played); }
    static int32_t GetPlayedNumber(void) noexcept { return s_Played; }
    static void SetPlayed(int32_t Who) noexcept { s_Played = Who; }

    /**
     * @brief Where the numbers of each level come from; null for none. Takes the level of the save again, and fills life and magic up.
     * 0x140407A60 and slot 26, 0x140407A70 (read).
     */
    void SetSpec(const snow::StatusSpec* pSpec) noexcept;

    const snow::StatusSpec* GetSpec(void) const noexcept { return m_pSpec; }

    /** @brief The row of its level; null without a spec. 0x140407430 (read). */
    const snow::StatusSpecLevel* GetLevelSpec(void) const noexcept { return FindLevel(GetLevel()); }

    /** @brief The numbers of a level. 0x140407AD0 (read), slot 28. */
    void SetLevel(int32_t Level, bool TakesItsExperience, bool FillUp) noexcept;

    /** @brief 0x140406F10 (read). @return whether a level was reached */
    /** @param LevelsUp whether a level that it reaches comes at once, and not in the next frame. 0x140406F10 (read) */
    bool AddExperience(int32_t Amount, bool LevelsUp = true) noexcept;

    /** @brief How many levels up the experience leads; each fills life and magic. 0x140407070 (read), slot 27. */
    bool LevelUp(void) noexcept;

    /** @brief How much of it is missing for the next level; 0 at the last one. In 0x1404D8100 (read). */
    int32_t GetMissingExperience(void) const noexcept;

    /** @brief The weapon that is chosen; its level is in the save. Without one the numbers stay as they are. */
    void SetWeapon(const snow::WeaponSpec* pWeapon) noexcept { m_pWeapon = pWeapon; }

    /**
     * @brief The parts of the full guard between which a hit is stopped: CPlayerParam +0x34 and +0x38. 0 for none, as SetSpec leaves
     * them.
     */
    void SetGuardSteps(float From, float To) noexcept;

    float GetMagic(void) const noexcept;
    float GetMaxMagic(void) const noexcept { return m_MaxMagic; }

    /** @brief 0x140408470 (read). */
    void SetMagic(float Value) noexcept;

    int32_t GetMagicAttack_maybe(void) const override;

    /** @brief What magic takes of endurance and guard: the level's numbers without the weapon. 0x1404081C0 and 0x140408260 (read). */
    int32_t GetMagicEnduranceAttack(void) const noexcept { return m_EnduranceAttack; }
    int32_t GetMagicGuardAttack(void) const noexcept { return m_GuardAttack; }
    int32_t GetAttack(void) const override;
    int32_t GetGuardAttack(void) const override;
    int32_t GetEnduranceAttack(void) const override;

    /** @brief For how heavy a weapon it is strong enough. 0x140407D10 (read), but for the words on weapons, which add percents. */
    int32_t GetPower(void) const noexcept;
    int32_t GetDefence(void) const override;
    int32_t GetMagicDefence_maybe(void) const override;

    /**
     * @brief While somebody talks in a fight the blows of all who are played count as on a lower level at most, and their weapons as new:
     * _SetPlayerSideLevelCap and _ResetPlayerSideLevelCap, 0x1403B1870 and 0x1403B0640 (read). Retail has one for each of the three, but
     * the commands only change them together. @param Level kNoCap for none
     */
    static void SetLevelCap(int32_t Level) noexcept;
    static constexpr int32_t kNoCap = -1;

    int32_t GetLevel(void) const override;
    int32_t GetLife(void) const override;
    int32_t GetGuard(void) const override { return static_cast<int32_t>(m_Guard); }

    /** @brief Always the same, and nothing lowers it: they never stagger by it. Slots 14, 17, 20 and 23 (read). */
    int32_t GetEndurance(void) const override { return kEndurance; }
    int32_t GetMaxLife(void) const override { return m_MaxLife; }
    int32_t GetMaxGuard(void) const override;
    int32_t GetMaxEndurance(void) const override { return GetEndurance(); }

    void SetLife(int32_t Value) override;
    void SetGuard(int32_t Value) override;
    void SetEndurance(int32_t) override {}
    void SetMaxLife(int32_t Value) override;
    void SetMaxGuard(int32_t Value) override { m_MaxGuard = Value; }
    void SetMaxEndurance(int32_t) override {}

    float GetGuardStepFrom(void) const override;
    float GetGuardStepTo(void) const override;

private:
    /** @brief The four numbers in the save. On the way to ending E the player's are others: 0x1403BBEC0 and those next to it (read). */
    struct Record
    {
        int32_t& m_Life;
        float& m_Magic;
        int32_t& m_Level; // 0 is the first
        int32_t& m_Experience;
    };

    Record GetRecord(void) const noexcept;

    /** @brief A number of its own by one of the weapon's percentages. */
    int32_t TakePart(int32_t Value, int32_t snow::WeaponStrength::*Percentage, bool IsCapped = false) const noexcept;

    /** @brief 0x140407470 and 0x140407300 (read). */
    int32_t GetAttackOfLevel(void) const noexcept;
    const snow::StatusSpecLevel* FindLevel(int32_t Level) const noexcept;

    static inline int32_t s_Played = 0;
    static inline int32_t s_LevelCap = kNoCap;

    int32_t m_Who; // +0x10
    GameSaveData& m_Save;
    int32_t m_MaxLife = 0;                     // +0x18
    float m_MaxMagic = 0.0f;                   // +0x1C
    float m_Guard = 0.0f;                      // +0x2C
    int32_t m_MaxGuard = 0;                    // +0x30
    float m_GuardStepFrom = 0.0f;              // +0x34
    float m_GuardStepTo = 0.0f;                // +0x38
    int32_t m_Attack = 0;                      // +0x3C
    int32_t m_MagicAttack = 0;                 // +0x40, who asks for it is not known
    int32_t m_GuardAttack = 0;                 // +0x44
    int32_t m_EnduranceAttack = 0;             // +0x48
    int32_t m_Defence = 0;                     // +0x4C
    int32_t m_MagicDefence = 0;                // +0x50
    const snow::StatusSpec* m_pSpec = nullptr; // +0x58
    const snow::WeaponSpec* m_pWeapon = nullptr;
};
