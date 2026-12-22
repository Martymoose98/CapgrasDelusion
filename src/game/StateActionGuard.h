#pragma once

#include <cstdint>

#include "game/CActor.h"
#include "game/GuardWalk.h"
#include "game/StateActionSequential.h"

namespace snow
{

/**
 * @brief The weapon held against blows, as a chain of actions: "guard", "stay_guard" for who stands, "dash_guard" out of a dash and
 * "dodge_f_guard" and the like out of a dodge. Class name from RTTI (vtable 0x140C31298). Whether the guard is up, and that the button has
 * been let go, is in the actions (flags 54, 55 and those of the chain). The middle one leaves the body to standing and walking, which have
 * actions of their own for that (command::ModeActions); walking is in m_Walk, for the body does not turn to where it goes meanwhile.
 */
class StateActionGuard final : public StateActionSequential
{
public:
    /**
     * @param IsPressed whether the button has just gone down; else it has been held since before
     * @param GoesOn whether the arms are up already
     */
    StateActionGuard(ActorActionBody& Actor, bool IsPressed, bool GoesOn);

    Wish GetWish(void) const noexcept override { return Wish::Guard; }

    /** @brief 4: 0x140592D30 (read). */
    void OnStart(void) override;

    /** @brief 7: 0x140593B80 (read): it ends when guarding is forbidden. */
    bool Update(float Seconds) override;

    GuardWalk* GetGuardWalk(void) noexcept override { return &m_Walk; }

protected:
    /** @brief 18: 0x140591F50 (read). */
    void StartPart(Part Next) override;

private:
    bool Stands(void) const noexcept;

    bool m_bIsPressed; // +0xF0
    GuardWalk m_Walk;
};

/**
 * @brief A guard at the right moment: the blow costs nothing, whoever has struck staggers, and time stands still for a moment. Class name
 * from RTTI (vtable 0x140C31368). Not built: that the attacker is pushed away (0x140593230).
 */
class StateActionJustGuard final : public StateActionSequential
{
public:
    /** @param HitFlags DamageFlag, of the blow */
    StateActionJustGuard(ActorActionBody& Actor, const CActor::Handle& Attacker, uint32_t HitFlags);

    Wish GetWish(void) const noexcept override { return Wish::Guard; }

    /** @brief 4 and 5: 0x140592F90 and 0x140592CB0 (read). */
    void OnStart(void) override;
    void OnEnd(void) override;

    /** @brief 7: 0x140593C00 (read). */
    bool Update(float Seconds) override;

    /** @brief 12: 0x140593230 (read). */
    void HandleFlag(uint8_t Flag) override;

private:
    CActor::Handle m_Attacker;  // +0x18C
    uint32_t m_HitFlags;        // of the hit at +0xF0
    bool m_bMayStrike = false;  // +0x1CC, the action lets a blow in
};

} // namespace snow
