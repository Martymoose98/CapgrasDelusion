#pragma once

#include "game/ActorMan.h"
#include "game/CActorVehicle.h"

/**
 * @brief A crate or a barrel: one blow breaks it, and there may be something in it. Class name from RTTI (vtable 0x140B157F8); it is one of
 * the enemies, with a row in their table, but only the thing in it comes from there. The things of later in the game that are of this
 * class, too (157 to 159), are not built, and neither are words that lie in one (0x140373200).
 */
class CActorCasketBox final : public CActorVehicle
{
public:
    /** @brief 0x1401A0AD0, with the sizes out of 162, 0x1401A17C0 (read). */
    explicit CActorCasketBox(ActorMan::ClassNumber Class);

    /** @brief 18: 0x14005E910 (read). */
    bool IsShieldedByWalls(void) const noexcept override { return false; }

    /** @brief 82: 0x140041470 (read) knows of no ball; and so nobody aims at it: 85, 0x1401A1100 (read). */
    int32_t GetHitBallCount(void) const noexcept override { return 0; }

    /** @brief 212 to 214. */
    std::optional<tp::K_MATH::CVector> GetHitBox(void) const noexcept override;

    /** @brief 353: 0x14005E910 (read). */
    bool BurnsInLight(void) const noexcept override { return false; }

    /** @brief 157: 0x1401A0A60 (read): a broken one is gone with the next frame. */
    bool ExecuteFourth(float Seconds) override;

    bool IsBroken(void) const noexcept { return m_bIsBroken; }

protected:
    /** @brief 171: 0x1401A1930 with 0x1401A09B0 (read). How strong the blow is does not matter. */
    bool TakeHit(DamageInfo& Hit, DamageResult& Result, int32_t Ball) override;

private:
    /** @brief 418: 0x1401A0790 (read): what was in it is there now, and it bursts. */
    void Break(void);

    /** @brief 409 and 410: 0x1401A0DC0 and 0x1401A0EB0 (read). */
    void ShowSplinters(bool WasEmpty) const;

    ActorMan::ClassNumber m_Class;
    float m_HalfEdge = 0.0f;  // +0x15080
    bool m_bIsBroken = false; // +0x16960
};
