#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "game/CActor.h"
#include "libtp/math/KMath.h"

/** @brief A place where the player can press the button to do something: a door, a sign, something that glitters. 0xD8 bytes in retail. */
struct ActionTarget
{
    static constexpr int32_t kNoId = -1;

    int32_t m_Id = 0;                   // +0x00, that of the callback which it calls
    CActor::Handle m_Actor;             // +0x0C: somebody whom it goes along with, and who hears of it instead
    tp::K_MATH::CMatrix m_Place;        // +0x60
    float m_ShowDistance = 0.0f;        // +0x18: from there on its marker shows
    float m_Reach = 0.0f;               // +0x1C, without the player's own radius; below 0 any
    float m_ReachUp = 0.0f;             // +0x20
    float m_LeastFacing = -1.0f;        // +0x24: the cosine of how far it may be turned away from the player
    float m_LeastPlayerFacing = -1.0f;  // +0x28: and the player from it
    float m_MarkerHeight = 0.0f;        // +0xA4
    int32_t m_Symbol = 0;               // of the marker, the scripts' own number
    bool m_bStaysAfterUse = false;      // the opposite of +0x38
    bool m_bHasFourSides = false;       // it can be used from each: the blocks', with the symbol 5 (0x14035FE90, read)

    /** @brief Whether somebody at this place, who looks that way, can use it. 0x14035FB20 (read). */
    bool IsInReach(const tp::K_MATH::CMatrix& Player, float PlayerRadius) const noexcept;
};

/**
 * @brief All such places of a map. The object is at 0x141196090, without type information; the name is ours. What hangs over them is in
 * ActionTargetMarkers, and which button to press in ActionHelp.
 */
class ActionTargets
{
public:
    static constexpr size_t kCapacity = 256;

    static ActionTargets& GetInstance(void);

    /** @brief 0x14035CF90 (read). With all places taken it does nothing. */
    void Add(const ActionTarget& New);

    /** @brief 0x140360650 (read). */
    void Remove(int32_t Id);

    /** @brief The one of an actor. 0x140360750 (read). */
    void RemoveOf(const CActor::Handle& Actor);
    void Clear(void) noexcept;

    /** @brief Finds the nearest one that the player can use now. A part of 0x14035D740 (read). */
    void Update(const tp::K_MATH::CMatrix* pPlayer, float PlayerRadius, bool IsPaused) noexcept;

    std::span<const ActionTarget> GetTargets(void) const noexcept { return m_Targets; }

    /** @brief The one that a press of the button would use, or null. +0xE040. */
    const ActionTarget* GetCurrent(void) const noexcept;

    /**
     * @brief The button was pressed: the script hears of it, or the actor. A part of 0x14035CA50 (read).
     * @return whether there was anything to use.
     */
    bool Press(CActor* pPlayer);

private:
    static constexpr size_t kNone = static_cast<size_t>(-1);

    std::vector<ActionTarget> m_Targets;
    size_t m_Current = kNone;
};
