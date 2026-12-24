#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "game/ActionMagic.h"

namespace snow
{

/**
 * @brief The magics that the player has begun: at most four, each of another kind. Class name from RTTI (vtable 0x140C92DD8, at +0x67CA0 of
 * the player). Built so far: what belongs to all of them, the dark blast, the lance and the hand.
 */
class ActionMagicController
{
public:
    static constexpr size_t kMost = 4;

    explicit ActionMagicController(ActorPlayable& Player) noexcept : m_Player(Player) {}
    ~ActionMagicController(void) = default;

    /** @brief 0x14053D860 (read). @param InAttack while the player strikes @return false if it cannot begin, or is not built */
    bool Begin(Wish Which, bool InAttack);

    /** @brief 0x14053BB40 (read). Null for none. */
    ActionMagicBase* Find(Wish Which) const noexcept;

    /** @brief The one that is held, or null. 0x14053BBA0 (read). */
    ActionMagicBase* FindHeld(void) const noexcept;

    /** @brief Whether magic power comes back: not while one is held or let go, but for the blast. 0x14053BFB0 (read). */
    bool IsMagicFree(void) const noexcept;

    /** @brief 0x14053C210 (read): they go on, and those that are over go. */
    void Update(float Seconds);

    /** @brief Whether one is held or waits for its moment. 0x14053C140 (read). */
    bool IsAnyHeld(void) const noexcept;

    /** @brief The one that has steps to show on the gauge, or null. */
    const ActionMagicBase* FindWithSteps(void) const noexcept;

    /** @brief The part of 0x14053C700 (read) that belongs to them. */
    void LastUpdate(void);

    /** @brief 0x14053C590 (read). */
    void OnMessage(uint8_t Message, float Value);

    /** @brief The same, for what only the hands understand: the commands 119 and 120. */
    void OnJoin(const command::JoinHands& How);
    void OnStrike(const command::StrikeWithHand& How);

    /** @brief The player's action for one of them begins or ends: ActorActionBody::OnMagicAction. */
    void OnAction(Wish Which, bool Begins);

    /** @brief All of them are over at once. 0x14053C9D0 (read). */
    void Clear(void);

    bool IsEmpty(void) const noexcept { return m_Magics.empty(); }

private:
    ActorPlayable& m_Player;
    std::vector<std::unique_ptr<ActionMagicBase>> m_Magics; // +0x20
};

} // namespace snow
