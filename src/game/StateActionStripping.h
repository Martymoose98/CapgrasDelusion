#pragma once

#include "game/CActor.h"
#include "game/PlaceMover.h"
#include "game/StateActionBase.h"

namespace snow
{

class ActorPlayable;

/**
 * @brief The player bends down to a dead animal and takes what it leaves. Class name from RTTI (vtable 0x140C94648), of the kind
 * StateActionSpecial. Not built: for one kind of animal (+0x1D8 is 29) retail measures the place from the bone of its spine.
 */
class StateActionStripping final : public StateActionBase
{
public:
    /** @brief Message 27 in 0x1406C4E60 (read). */
    StateActionStripping(ActorPlayable& Player, const CActor& Body) noexcept;

    bool HasHands(void) const noexcept override { return true; }

    /** @brief 4: 0x140583800 with 0x140583030 (read in parts: from where it stands is ours, see the class). */
    void OnStart(void) override;

    /** @brief 5: 0x140581070 with 0x140580E20 (read). */
    void OnEnd(void) override;

    /** @brief 7: 0x140585FE0 (read). */
    bool Update(float Seconds) override;

    /** @brief 12: 0x1405846B0 (read): the hand is there. */
    void HandleFlag(uint8_t Flag) override;

    /** @brief What the action says with its command of that number. */
    static constexpr uint8_t kFlag_Takes = 101;

private:
    /** @brief 22: 0x140581250 (read). */
    void Take(void);

    ActorPlayable& m_Player;
    PlaceMover m_Mover;
    CActor::Handle m_Body;  // +0xE0
    bool m_bIsThere = false; // the line of its source at +0xE8
    bool m_bTakes = false;  // +0x10C
    bool m_bHasTaken = false; // +0x10D
};

} // namespace snow
