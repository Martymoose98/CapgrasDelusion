#pragma once

#include "game/CActorVehicle.h"
#include "game/CSteeringBird.h"

/**
 * @brief The eagles over the fields. Class name from RTTI (its functions at 0x140B133D0; between it and CActorVehicle there is only the
 * empty CActorBird). It sits if there is ground under it where a script puts it, else it flies: some beats straight on, then a curve.
 */
class CActorEagle final : public CActorVehicle
{
public:
    /** @brief 0x14019E590 (read). */
    CActorEagle(void);

    /** @brief 162: 0x14019F9D0 (read). */
    void Begin(void) override;

    /** @brief 157 and 158: 0x14019FD70 and 0x14019FF80 (read). */
    bool ExecuteFourth(float Seconds) override;
    void UpdateModel(float Seconds) override;

    /** @brief 372: 0x14019F730 (read). */
    bool HandleStateMessage(const StateMessage& Message) override;

    /** @brief 106: 0x14003EA60 (read): it can fly, so no way down is a fall to it. The name was given to those who go up walls. */
    bool IsClimbing_maybe(void) const noexcept override { return true; }

    /** @brief 201: it lies in the curve. */
    tp::K_MATH::CMatrix GetModelPlace(void) const noexcept override;

    CStateMachine<CActorEagle>& GetStates(void) noexcept { return m_States; }

    /** @brief One of its own motions. */
    bool PlayBird(BirdMotion Motion, const MotionWish& Wish);
    BirdMotion GetBirdMotion(void) const noexcept { return m_Motion; }

    /** @brief Where it was put. +0x14FE0. */
    const tp::K_MATH::CVector& GetStart(void) const noexcept { return m_Start; }

    /**
     * @brief Whether somebody who makes a noise is near: 0x1402B1470 (read), but for how it adds up, because a bird flies off at the first
     * bit. Only players make one (ActorPlayable's 71, 0x1406BAB60), and none while they stand.
     */
    bool IsFrightened(void) const;

private:
    CStateMachine<CActorEagle> m_States; // +0x169C0
    BirdMotion m_Motion = BirdMotion::Sit;
    tp::K_MATH::CVector m_Start;
};
