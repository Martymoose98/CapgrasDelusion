#pragma once

#include <cstdint>

#include "game/AttackKey.h"

namespace snow
{

/**
 * @brief What may cut an action short. +0x414 to +0x41D of the controller, which the action command 105 changes. Class name from RTTI
 * (snow::command::ActionCancel). A new state begins with nothing.
 */
class ActionCancel
{
public:
    /** @brief The numbers of the command. */
    enum class What : uint8_t
    {
        Move = 0, // walking, running and dashing
        Fall = 1,
        Jump = 2,
        OnGround = 3, // moving and landing
        Light = 4,
        Heavy = 5,
        Finisher = 6,
        Dodge = 7,
        Guard = 8,
        MagicAndCharge = 9,
        Magic = 10,
        Charge = 11,
        KaineSpin = 12,
        KaineDash = 13,
        Weapon = 14, // to change it
        Everything = 15,
    };

    /** @brief Two blows can be asked for in two ways, which are let in on their own. */
    enum class By : uint8_t
    {
        Pressed = 0,
        Held = 1,
        Both = 2,
    };

    /** @brief 0x1406982B0 (read). */
    void Set(What Which, By Way, bool Value) noexcept;

    /** @brief The same until the next action begins: then it is again as it was before. */
    void SetForAction(What Which, By Way, bool Value) noexcept;

    /** @brief The action is over. 0x14055F030 (read). */
    void EndAction(void) noexcept;

    void Clear(void) noexcept { *this = {}; }

    bool Allows(What Which) const noexcept { return (m_Bits & GetMask(Which, By::Both)) != 0; }
    bool AllowsPressed(Wish Which) const noexcept { return (m_Bits & GetBit(Which, By::Pressed)) != 0; }
    bool AllowsHeld(Wish Which) const noexcept { return (m_Bits & GetBit(Which, By::Held)) != 0; }

private:
    static uint64_t GetBit(Wish Which, By Way) noexcept;
    static uint64_t GetMask(What Which, By Way) noexcept;

    // Retail has bytes and two words for this; here it is one word, with a bit each: the wishes pressed, held, and then the rest.
    uint64_t m_Bits = 0;
    uint64_t m_ChangedByAction = 0;
    uint64_t m_BeforeAction = 0;
};

} // namespace snow
