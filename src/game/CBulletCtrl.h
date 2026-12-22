#pragma once

#include <array>
#include <cstdint>

#include "game/BulletAims.h"
#include "game/CActor.h"
#include "game/CAudioMan.h"
#include "libtp/effect_lib/CEffectMan.h"

struct CollisionHit;

/** @brief What whoever shoots changes about a bullet. 72 bytes in retail, set up in 0x14063DDC0 and copied in 0x14031DBC0 (read). */
struct BulletOrder
{
    static constexpr int32_t kByRow = -1; // what the bullet's row says

    uint32_t m_Flags = 0;           // +0x00, of DamageFlag, beside the bullet's own
    int32_t m_Number = 0;           // +0x0C, DamageInfo::m_Number
    int32_t m_Kind = 3;             // +0x18, DamageInfo::m_Kind
    int32_t m_Life = kByRow;        // +0x1C, its strength against each of the three
    int32_t m_Guard = kByRow;       // +0x20
    int32_t m_Endurance = kByRow;   // +0x24
    int32_t m_Unknown28 = 0;        // +0x28, 1 to 3 for the shots of the dark blast
    bool m_bHasOwnTime = false;     // +0x34, flies on while the game's time stands still
    float m_Speed = -1.0f;          // +0x38, km/h
    float m_Seconds = -1.0f;        // +0x3C, its life
};

/**
 * @brief Something that has been shot: an actor of BulletMan's, which flies, meets the level and hurts whom it touches. Class name from RTTI
 * (vtable 0x140AE36D0, 248 functions, the first 234 of them CActor's). The names of the functions are ours; the number behind each is its
 * place in the vtable.
 */
class CBulletCtrl : public CActor
{
public:
    static constexpr uint32_t kKind = 0x40; // what it is to others: 0x14031BDA0
    static constexpr size_t kEffects = 4;

    /** @brief 0x14031C060 and 0x14031F5C0 (read). */
    CBulletCtrl(void) noexcept;
    ~CBulletCtrl(void) override;

    /** @brief Who has shot it. +0x1610. */
    void SetShooter(const Handle& Shooter) noexcept { m_Shooter = Shooter; }

    /** @brief 78: 0x140119600 (read). Null once the shooter is gone. */
    const CActor* GetMaster(void) const noexcept override { return Find(m_Shooter); }

    /** @brief At whom it flies. +0x1604. */
    void SetAim(const BulletAims::Aim& Aim) noexcept { m_Aim = Aim; }

    /** @brief Whom it can hit: a set of CActor::Kind. +0x1518. */
    void SetTeams(uint32_t Kinds) noexcept { m_Teams = Kinds; }

    /** @brief Where it begins, and as if it had always been there. In 0x14031BDA0 (read). */
    void SetStart(const tp::K_MATH::CMatrix& Place) noexcept;

    /** @brief In 0x14031DBC0 (read). */
    virtual void SetOrder(const BulletOrder& Order) noexcept;

    /** @brief 162: it begins to fly. 0x14031B160 (read). */
    virtual bool Begin(void);

    /** @brief After so many seconds; until then it is not there. +0x1578. */
    void SetWaiting(float Seconds) noexcept { m_Waiting = Seconds; }

    /** @brief One frame of its life, up to where it wants to go. 0x14031AF80 (read). @return false when it can be deleted */
    bool Fly(float Seconds);

    /** @brief The part of 0x140317640 (read) that belongs to one bullet: it waits, flies, meets the level, goes its way and hurts. */
    bool Update(float Seconds);

    /** @brief It is over: hits a last time where it is now, and lets go of its effects. 0x140317430 and 0x1403188A0 (read). */
    void End(void);
    bool HasEnded(void) const noexcept { return m_EndFrames != 0; }

    /** @brief 204: 0x14031BB20 (read): the effects go along. */
    void ApplyWay(void) noexcept override;

    /** @brief 240 and 241: it has met something of the level, or of an actor. */
    virtual void OnMeetLevel(const CollisionHit& /*Hit*/) { End(); }

    /** @brief 173: 0x14031B240 (read), but for a sound of its own. */
    void OnOwnHit(CActor& Target, const DamageResult& Result, const DamageInfo& Hit) override;

    /** @brief Metres in 1/60 s, for a speed as the tables have it. In 0x1403237E0 (read). */
    static constexpr float GetWayPerFrame(float KilometresPerHour) noexcept
    {
        return KilometresPerHour * kMetresPerKilometre / kMinutesPerHour / kSecondsPerMinute / kFramesPerSecond;
    }

protected:
    static constexpr float kFramesPerSecond = 60.0f;

    /** @brief 238: where it goes in this frame. */
    virtual void Move(float Seconds) = 0;

    /** @brief 236: the hit of this frame. */
    virtual void AddHit(float Size) = 0;

    /** @brief 243: the end, for those who see it. */
    virtual void OnEnd(void) {}

    /** @brief Straight on. 0x14031AF10 (read). */
    void MoveStraight(float Seconds) noexcept;

    /** @brief A new blow: whoever has been hit can be hit again. 0x14031B540 (read). */
    void RenewBlow(void) noexcept;

    Handle m_Shooter;
    BulletAims::Aim m_Aim;                                               // +0x1604 to +0x160C
    BulletOrder m_Order;                                                 // +0x1520
    uint32_t m_Teams = 0;                                                // +0x1518
    uint32_t m_Blow = 0;                                                 // +0x14F4
    float m_Seconds = 0.0f;                                              // +0x15BC, what is left of its life
    float m_Speed = 0.0f;                                                // +0x15C0, metres in 1/60 s
    float m_Size = 0.5f;                                                 // +0x1590
    bool m_bMeetsWalls = true;                                           // +0x15A4 to +0x15A6: what it does not pass
    bool m_bMeetsFloors = true;
    bool m_bMeetsBoxes = true;
    bool m_bHasExpired = false;                                          // +0x1571, ended because its time was over
    std::array<tp::effect_lib::CEffectHandle, kEffects> m_Effects;       // +0x1630, that go along
    SoundHandle m_FlyingSound = {};                                      // +0x1568

private:
    static constexpr float kMetresPerKilometre = 1000.0f;
    static constexpr float kMinutesPerHour = 60.0f;
    static constexpr float kSecondsPerMinute = 60.0f;

    void StopEffects(void) noexcept;
    void MeetLevel(void);

    float m_Waiting = 0.0f;
    int32_t m_EndFrames = 0;       // +0x14F0, above 0 it has ended
    tp::K_MATH::CVector m_LastPlace; // +0x1500, from where it is tried against the level
};
