#pragma once

#include <cstdint>

#include "libtp/math/KMath.h"

/** @brief A stick, or keys that stand for one: -1 to 1, right and up are positive. */
struct StickInput
{
    float m_X = 0.0f;
    float m_Y = 0.0f;
};

/** @brief The buttons for fighting. What the four slots do is in the save: guarding, evading and magic. The names are ours. */
enum class FightButton : uint8_t
{
    Light = 0, // logical button 0x200000A
    Heavy = 1, // 0x200000B
    Slot1 = 2, // 0x200000D to 0x2000010: the shoulder buttons and the triggers
    Slot2 = 3,
    Slot3 = 4,
    Slot4 = 5,
    LockOn = 6, // the right stick, pressed: held for a while it is for the camera
    Count = 7,
};

/** @brief What the player's hands ask for in this frame. Retail has some buttons more. The name is ours. */
struct PlayerInput
{
    StickInput m_Move;
    StickInput m_Look;           // of the stick and the arrow keys
    StickInput m_LookMouse;      // how far the mouse has moved, in pixels
    bool m_bJumpPressed = false; // logical button 0x2000009
    bool m_bJumpHeld = false;    // the same while it is down
    bool m_bUsePressed = false;  // logical button 0x2000011: a door, somebody to talk to
    bool m_bUseHeld = false;     // the same while it is down
    bool m_bResetsView = false;  // the right stick is pressed
    bool m_bSwitchPressed = false; // ours: the one who goes along is played instead
    uint8_t m_FightHeld = 0;     // a bit for each FightButton that is down
};

/** @brief What counts while a scene runs. The name is ours. */
struct SkipInput
{
    bool m_bHasAny = false; // a button, a stick, a key or a button of the mouse. 0x1403BFD40 (read)
    bool m_bSkips = false;  // Start or Escape went down. 0x1403BFF40 (read)
};

namespace snow
{

/**
 * @brief The stick as a direction over the ground, seen by a camera, as long as the stick is out. An axis that is out by less than a
 * twentieth counts as let go. 0x1406A48B0 (read).
 * @param Camera looks along its third column and has its left in the first.
 */
tp::K_MATH::CVector TurnByCamera(const tp::K_MATH::CMatrix& Camera, const StickInput& Stick) noexcept;

/** @brief The other way round, for hands that are moved by the program: the stick, all the way out, for a way over the ground. Ours. */
StickInput FindStick(const tp::K_MATH::CMatrix& Camera, const tp::K_MATH::CVector& Way) noexcept;

} // namespace snow
