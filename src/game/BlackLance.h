#pragma once

#include <cstdint>

#include "game/ActorActionBody.h"
#include "game/CBulletCtrl.h"
#include "game/MagicSpec.h"

namespace snow
{

/**
 * @brief One of the lances that a charge puts round the book. It waits there until it is let go, goes through whomever it meets, and stops
 * at a wall. Class name from RTTI (vtable 0x140C29658).
 */
class BlackLance final : public CBulletCtrl
{
public:
    /** @param Spec has to stay @param Strength of the player's magic, for the hits */
    BlackLance(const BlackLanceSpec& Spec, const AttackStrength& Strength) noexcept;

    /** @brief 162: 0x140575390 (read), with the first part of 0x140574CE0. */
    bool Begin(void) override;

    /** @brief Where it waits. */
    void Hover(const tp::K_MATH::CMatrix& Place) noexcept { m_Matrix = Place; }

    /** @brief Off it goes. 0x140576560 (read). */
    void LetGo(void);
    bool IsLetGo(void) const noexcept { return m_bIsLetGo; }

    /** @brief 70: 0x14053BE70 (read). */
    uint32_t GetTargets(void) const noexcept override;

    /** @brief 240 and 241: 0x140575CA0 and 0x140575AA0 (read). */
    void OnMeetLevel(const CollisionHit& Hit) override;

    /** @brief 173: 0x140575850 (read), but for being thrown back, and what the one hears who is killed. */
    void OnOwnHit(CActor& Target, const DamageResult& Result, const DamageInfo& Hit) override;

protected:
    /** @brief 238: 0x140574F10 (read), but for riding. */
    void Move(float Seconds) override;

    /** @brief 159: 0x140576220 (read), but for how it gets shorter in a wall. */
    void LastUpdate(float Seconds) override;

    /** @brief In 159: 0x140576220 (read) with 0x140537470: as a blow of a weapon, with the strength of magic. */
    void AddHit(float Size) override;

    /** @brief 243: 0x140575420 (read). */
    void OnEnd(void) override;

private:
    /** @brief The effects look the other way: 0x140576220 (read). */
    tp::K_MATH::CMatrix GetEffectPlace(void) const noexcept;

    const BlackLanceSpec& m_Spec; // +0x16D8
    AttackStrength m_Strength;
    bool m_bIsLetGo = false;      // +0x16A5
    bool m_bHasMetWall = false;   // +0x16B4
};

} // namespace snow
