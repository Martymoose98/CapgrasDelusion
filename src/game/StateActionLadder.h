#pragma once

#include <cstdint>
#include <string>

#include "game/Ladders.h"
#include "game/PlaceMover.h"
#include "game/StateActionBase.h"

namespace snow
{

class ActorPlayable;

/**
 * @brief The player on a ladder: from the first hold to the last step, up by climbing or in jumps, down by sliding. The motions take the
 * body along, and at the end of each it is put on its rung, so that nothing adds up. Class name from RTTI (vtable 0x140C94180).
 */
class StateActionLadder final : public StateActionBase
{
public:
    /** @brief 0x1406AFF30 and the end of 0x1406C6F20 (read). */
    StateActionLadder(ActorPlayable& Player, const Ladder& Where) noexcept;

    bool HasHands(void) const noexcept override { return true; }

    /** @brief 4: 0x140595750 (read), but for what the player carries (0x1406CA3C0). */
    void OnStart(void) override;

    /** @brief 5: 0x140595600 (read). */
    void OnEnd(void) override;

    /** @brief 7: 0x140595B80 (read). */
    bool Update(float Seconds) override;

    /** @brief 12: 0x140595B60 (read). */
    void HandleFlag(uint8_t Flag) override;

    /** @brief A hit takes the player off the ladder. In 0x1406C7B90 (read). */
    void OnHit(void) noexcept { m_bIsHit = true; }

    /** @brief Whether the player is still held by it, for the book. 0x1405954D0 (read). */
    bool IsHolding(void) const noexcept;

private:
    /** @brief Retail's numbers; the names are ours, by the actions. */
    enum class Step : int32_t
    {
        FitLower = 0,
        UpBegin = 1,
        UpStay = 2,
        Up = 3,
        UpEnd = 4,
        FitUpper = 5,
        DownBegin = 6,
        DownStay = 7,
        Down = 8, // nothing leads here in this version: whoever pulls the stick down slides
        DownEnd = 9,
        Jump = 10,
        JumpShorter = 11, // the same by two thirds
        JumpToTop4 = 12,  // over the upper end, from so many rungs under it
        JumpToTop2 = 13,
        JumpToTop3 = 14,
        JumpToTop5 = 15,
        SlideBegin = 16,
        Slide = 17,
        SlideStop = 18,
        SlideLand = 19,
        Catch = 20, // out of the air
        Release = 21,
        None = 22,
    };

    /** @brief The hand that is higher, for the names of the actions. */
    enum class Hand : int32_t
    {
        Left = 0,
        Right = 1,
        None = 2,
    };

    /** @brief A button that is pressed in the middle of an action counts for the next one. +0xE0. */
    enum class Asked : int32_t
    {
        No = 0,
        Now = 1,
        Before = 2, // while the action before this one went on
    };

    /** @brief What the player wants in this frame. */
    struct Wants
    {
        bool m_bUp = false;
        bool m_bDown = false;
        bool m_bJumps = false;
        bool m_bAsksForJump = false; // has pressed the button in this action
        bool m_bLetsGo = false;
    };

    /** @brief 0x140594370 (read). @param ChangesHand the other hand is higher now */
    void Begin(Step New, bool ChangesHand = false);

    /** @brief As far as there are rungs left. 0x140594110 (read). */
    void BeginJump(const Ladder::Rung& Rung);

    Wants ReadHands(void);
    void GoToPlace(float Seconds);

    /** @brief From where the body is to a place on the ladder, without a turn. */
    void MoveTo(const tp::K_MATH::CVector& Place, float Rate) noexcept;

    /** @brief At one of the ends, where the motion begins. @param IsUpper on top, with the back to the ladder */
    void FitTo(bool IsUpper) noexcept;

    /** @brief It walks and falls like everybody else again. */
    void LeaveLadder(void) noexcept;

    // The steps of Update; true when the state is over.
    void UpdateStay(const Wants& Hands, const Ladder::Rung& Rung);
    void UpdateUpBegin(const Wants& Hands, const Ladder::Rung& Rung);
    bool UpdateUpEnd(const Wants& Hands, const Ladder::Rung& Rung);
    void UpdateDown(float OverLowerEnd);
    void UpdateJump(const Wants& Hands, const Ladder::Rung& Rung, float Height);
    bool UpdateJumpToTop(void);
    void UpdateSlide(const Wants& Hands, const Ladder::Rung& Rung, float Height, float Seconds);
    bool UpdateRelease(void) const noexcept;

    ActorPlayable& m_Player;
    Ladder m_Ladder;                    // +0x18, a pointer there
    Step m_Step = Step::UpStay;         // +0x20
    Step m_NextStep = Step::None;       // +0x24, when the action is over
    Hand m_Hand = Hand::None;           // +0x28
    PlaceMover m_Mover;                 // +0x30
    Asked m_JumpAsked = Asked::No;      // +0xE0
    bool m_bWaits = false;              // +0xE4, the action has no end of its own: a button counts at once or not at all
    bool m_bMayNotJump = false;         // +0xE5
    bool m_bIsHit = false;              // +0xE6
    bool m_bReachesLowerEnd = false;    // +0xE7
};

} // namespace snow
