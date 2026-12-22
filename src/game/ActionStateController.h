#pragma once

#include <array>
#include <cstdint>

#include "game/ActionCancel.h"
#include "game/AttackKey.h"

namespace snow
{

/** @brief What an actor does with its feet. Retail's numbers. +0x438 of the controller. */
enum class MoveMode : int32_t
{
    Stand = 0,
    Walk = 1,
    Run = 2,
    Dash = 3,
    Brake = 4,
    Jump = 5,
    SecondJump = 6,
    Fall = 7,
    Land = 8,
};

/** @brief What the stick asks for, and how somebody was moving when they left the ground. */
enum class MoveKind : int32_t
{
    None = 0,
    Walk = 1,
    Run = 2,
    Dash = 3,
    Unknown = 4, // nobody has left the ground
};

/** @brief Whether the stick's length decides between walking and running. +0x3D0 of the controller. */
enum class MoveSetting : uint8_t
{
    Walk = 0,
    Run = 1,
    Dash = 2,
    ByStick = 3,
};

/** @brief Who plays the motions. +0x431 of the controller, set by 0x14066F750 and by the states themselves (read). */
enum class BodyUse : uint8_t
{
    Mode = 0,      // the mode: standing, walking, jumping, ...
    State = 1,     // the state alone; the mode only goes on in numbers
    UpperBody = 2, // the state for the upper body, the mode for the rest. Not built.
};

/** @brief How moving goes on after a state. +0x420 of the controller. */
enum class GoOn : int32_t
{
    AsItWas = 0,
    Anew = 1,        // with the action that begins it
    InTheMiddle = 2, // without that
};

/**
 * @brief What the states of an actor share. Class name from RTTI; it is at +0x15CB8 of the actor. Built so far: what standing, moving,
 * jumping and turning round need.
 */
struct ActionStateController
{
    static constexpr int32_t kFront = 0; // the side to which it goes: also 1 back, 2 left, 3 right, for one that keeps an eye on somebody
    static constexpr int32_t kNoSide = 4;

    float m_DashLetGoTime = 0.0f;                 // +0x39C, how long the stick has not asked for the dash, in the air
    MoveKind m_Kind = MoveKind::None;             // +0x3A0, what the stick asks for, and
    float m_KindTime = 0.0f;                      // +0x3A8, for how long
    bool m_bNextKindIsOld = false;                // +0x3AC, m_KindTime begins with a second when the stick asks for something else
    bool m_bMayNotJump = false;                   // +0x3B0
    bool m_bStaysInPlace = false;                 // +0x3B1, neither the stick nor gravity moves it
    bool m_bIsBeginning = false;                  // +0x3B3, the first action of walking or running goes on
    MoveSetting m_Setting = MoveSetting::ByStick; // +0x3D0
    bool m_bOutOfJump = false;                    // +0x3B2, the next blow is AttackKey::Situation::Jump
    bool m_bIsMagicAction = false;                // +0x41E, the action belongs to a magic
    bool m_bMagicAsUsual = false;                 // +0x3C0, in a blow, from its RaiseFlag::Flag_MagicAsUsual on
    bool m_bOutOfDodge = false;                   // +0x3C3, or Situation::Dodge
    int32_t m_DodgeSide = 0;                      // +0x3C4
    uint16_t m_MayBeCut = 0;                      // +0x3D4, a bit for each mode
    bool m_bGuardIsUp = false;                    // +0x408, which is a number there
    bool m_bGuardsInTime = false;                 // +0x40C, a blow that comes now meets a guard just in time
    bool m_bGuardGoesOn = false;                  // +0x40D, a guard by a button that is still held begins in the middle
    bool m_bGuardWasHeld = false;                 // +0x40E, it was begun that way, and that is never just in time
    bool m_bGuardIsForgotten = false;             // +0x3C0, a blow is no longer one out of a guard just in time
    ActionCancel m_Cancel;                        // +0x414
    GoOn m_GoOnAfter = GoOn::AsItWas;             // +0x420, left by the state that ends
    int32_t m_DodgedTo = kNoSide;                 // +0x42C, left by a dodge, for a guard that follows it
    BodyUse m_BodyUse = BodyUse::Mode;            // +0x431
    int32_t m_Side = kFront;                      // +0x434
    MoveMode m_Mode = MoveMode::Stand;            // +0x438
    MoveMode m_PreviousMode = MoveMode::Stand;    // +0x43C
    float m_ModeTime = 0.0f;                      // +0x440
    float m_RunTime = 0.0f;                       // +0x444, without a break; long enough, and it becomes a dash
    bool m_bDashMayBegin = false;                 // +0x448, in this frame
    float m_DashTime = 0.0f;                      // +0x44C
    bool m_bDashes = false;                       // +0x450, also in the air, when it has jumped out of a dash
    bool m_bHasJumpedTwice = false;               // +0x451
    bool m_bJumpBegins = false;                   // +0x452, still with both feet on the ground
    bool m_bFallsDeep = false;                    // +0x453
    bool m_bLandsGoingOn = false;                 // +0x454
    bool m_bBeginsAgain = false;                  // +0x456, the mode's action
    GoOn m_GoOn = GoOn::AsItWas;                  // +0x458, for that
    float m_JumpSpeed = 0.0f;                     // +0x468
    int32_t m_JumpCount = 0;                      // +0x470
    MoveKind m_JumpedFrom = MoveKind::Unknown;    // +0x4B0
    bool m_bMoveMayBegin = false;                 // +0x4C0
    bool m_bHasJustJumped = false;                // +0x461, in this frame
    AttackKey m_LastAttack;                       // +0x4D0, the blow that goes on
    AttackKey m_AttackBefore;                     // +0x4F0

    std::array<int32_t, static_cast<size_t>(Wish::Count)> m_AirCounts = {}; // +0x474, how often each was done since the last floor

    void StopDash(bool Entirely = true) noexcept
    {
        m_bDashes = m_bDashes && !Entirely;
        m_DashTime = 0.0f;
    }

    /** @brief What a state does not leave to the next one. 0x14069F4F0 (read). */
    void ResetForState(void) noexcept
    {
        m_DashLetGoTime = 0.0f;
        m_Kind = MoveKind::None;
        m_KindTime = 0.0f;
        m_bMayNotJump = false;
        m_bStaysInPlace = false;
        m_bIsBeginning = false;
        m_Setting = MoveSetting::ByStick;
        m_bOutOfJump = false;
        m_bOutOfDodge = false;
        m_DodgeSide = 0;
        m_MayBeCut = 0;
        m_bGuardIsUp = false;
        m_bGuardsInTime = false;
        m_bGuardGoesOn = false;
        m_bGuardWasHeld = false;
        m_bGuardIsForgotten = false;
        m_Cancel.Clear();
    }
};

} // namespace snow
