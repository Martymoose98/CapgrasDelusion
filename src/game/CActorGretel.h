#pragma once

#include <cstdint>

#include "game/CActorHansel.h"

/**
 * @brief The one of the bosses with a spear that is alone: class 43. Class name from RTTI (vtable 0x140B205B8); its states are the same
 * templates as those of the classes 41 and 42, so ours are theirs, too. It guards first, until the script lets it fight (message 303), then
 * it fights, and rages in the end.
 */
class CActorGretel final : public CActorHansel
{
public:
    // The parts of its fight, by the numbers of message 302. The first and the last are those of the others.
    static constexpr Phase kFights = Phase::Both;
    static constexpr Phase kRages = Phase::First;
    static constexpr Phase kLiesWithMark = Phase::Second;

    /** @brief 162 and 261: 0x1401CAA20 and 0x1401CE780 (read). */
    void Begin(void) override;

    /** @brief 181: 0x1401D1B40 (read): 303, too, which lets it fight. */
    int32_t HandleScriptMessage(int32_t Number, int32_t Value) override;

    /** @brief 299: that of everybody. */
    float GetLifeShare(void) const noexcept override { return CActorHuman::GetLifeShare(); }

    /** @brief 331: 0x1401C94E0 (run in an emulator for each eighth of a frame). */
    bool GetAttackHits(CAttacker::Hits& Hits, MotionNumber Motion, float Frame) const override;

    /** @brief 332: 0x1401C9E20 (run in an emulator). */
    bool GetAttackTrails(CAttacker::Trails& Trails, MotionNumber Motion) const override;

    /** @brief 0x1401D2130 (read). Guards: it guards and shoots; calm: it fights. */
    void SetMood(Mood New) override;
    void StartBattle(HanselDeed First) override;
    float GetApproachSpeed(void) const noexcept override;
    bool GuardsOnlyNear(void) const noexcept override { return true; }

    /** @brief It jumps at somebody, and its head is what hits. +0x16EC4. */
    void SetJumping(bool Value) noexcept { m_bIsJumping = Value; }

protected:
    /** @brief 171: 0x1401D1860 (read). */
    bool TakeHit(DamageInfo& Hit, DamageResult& Result, int32_t Ball) override;

    /** @brief 0x1401D2200 (read). */
    void SetPhase(Phase New) override;

private:
    bool GetJumpHits(CAttacker::Hits& Hits, float Frame) const;

    bool m_bIsJumping = false;
};
