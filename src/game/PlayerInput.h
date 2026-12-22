#pragma once

#include "libtp/math/KMath.h"

/** @brief A stick, or keys that stand for one: -1 to 1, right and up are positive. */
struct StickInput
{
    float m_X = 0.0f;
    float m_Y = 0.0f;
};

/** @brief What the player's hands ask for in this frame. Retail has sixteen buttons more, for fighting. The name is ours. */
struct PlayerInput
{
    StickInput m_Move;
    StickInput m_Look;           // of the stick and the arrow keys
    StickInput m_LookMouse;      // how far the mouse has moved, in pixels
    bool m_bJumpPressed = false; // logical button 0x2000009
    bool m_bUsePressed = false;  // logical button 0x2000011: a door, somebody to talk to
    bool m_bResetsView = false;  // the right stick is pressed
};

namespace snow
{

/**
 * @brief The stick as a direction over the ground, seen by a camera, as long as the stick is out. An axis that is out by less than a
 * twentieth counts as let go. 0x1406A48B0 (read).
 * @param Camera looks along its third column and has its left in the first.
 */
tp::K_MATH::CVector TurnByCamera(const tp::K_MATH::CMatrix& Camera, const StickInput& Stick) noexcept;

} // namespace snow
