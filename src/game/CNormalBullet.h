#pragma once

#include "game/BulletAbility.h"
#include "game/CBulletCtrl.h"

/** @brief A bullet out of the tables. Class name from RTTI (vtable 0x140B78780). Built so far: straight on, and to an aim. */
class CNormalBullet final : public CBulletCtrl
{
public:
    /**
     * @brief 245: 0x1403237E0 (read), with what 0x14031DBC0 does about the strength.
     * @param Row and Look have to stay @param HitsBullets for a shot of the player's
     */
    CNormalBullet(const BulletAbility& Row, const BulletLook& Look, float Strength, bool HitsBullets) noexcept;

    void SetOrder(const BulletOrder& Order) noexcept override;

    /** @brief 162: 0x140321780 (read). */
    bool Begin(void) override;

    /** @brief 240 and 241: 0x140322D90 and 0x140322760 (read), but for marks and for bullets that jump off. */
    void OnMeetLevel(const CollisionHit& Hit) override;

    /** @brief 173: 0x140321FE0 (read), but for those that are thrown back and those that give something. */
    void OnOwnHit(CActor& Target, const DamageResult& Result, const DamageInfo& Hit) override;

    /**
     * @brief The way that a bullet looks when it turns to its aim. In 0x140320DA0 (read).
     * @param Turn the share of the way there @return as long as the bullet is quick: from 0.3 to 1
     */
    static tp::K_MATH::CVector TurnTo(const tp::K_MATH::CVector& Forward, const tp::K_MATH::CVector& ToAim, float Turn) noexcept;

protected:
    /** @brief 238: 0x14031E730 (read), but for marks and effects on the ground. */
    void Move(float Seconds) override;

    /** @brief 236: 0x14031D6A0 (read). */
    void AddHit(float Size) override;

    /** @brief 243: 0x140321CF0 (read). */
    void OnEnd(void) override;

private:
    /** @brief 0x14031D360 (read). */
    static void ShowEffect(int32_t Number, float Scale, const float (&Color)[3], const tp::K_MATH::CMatrix& Place);
    static void PlaySound(const BulletSound& Sound, const tp::K_MATH::CVector& Place);

    /** @brief Where the point is that it flies to, or false for one that flies on. 0x14031ED30 (read). */
    bool FindAim(float Seconds, tp::K_MATH::CVector& Place) noexcept;

    /** @brief 0x140320DA0 (read). */
    void MoveToAim(float Seconds) noexcept;

    /** @brief 0x14031F770 (read). */
    void Stand(float Seconds) noexcept;

    const BulletAbility& m_Row; // +0x16B0
    const BulletLook& m_Look;   // +0x16B8
    float m_Strength;           // +0x19E8
    uint32_t m_Flags;           // +0x151C, of DamageFlag
    int32_t m_MoreTargets;      // +0x19D8
    float m_AimSeconds = 0.0f;  // +0x19EC, for which it has turned to its aim
    float m_AimDelay;           // +0x19F0
    float m_BlowSeconds = 0.0f; // +0x19F8
    tp::K_MATH::CVector m_Extent; // +0x1A20
    float m_Ring;               // +0x1A40

    // What they grow by in a second: +0x1A08, +0x1A30 and +0x1A44.
    float m_Growth = 0.0f;
    tp::K_MATH::CVector m_ExtentGrowth;
    float m_RingGrowth = 0.0f;
    float m_GrowSeconds; // +0x19FC, what is left of the time in which one that stands takes its shape
};
