#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "game/EventSceneText.h"

/**
 * @brief What the cuts before one leave behind that nobody takes back when they end. Ours, for a program that goes to a cut without having
 * played those before it: the game always comes to a cut through all others, or begins there without caring (0x14039C0E0, read).
 *
 * Effects, lamps, cards, the book, the numbers of materials and added motions are not here: each cut ends its own.
 */
struct EventPast
{
    /** @brief A motion that somebody began. Which one is the last is only known where the motions are: a name may not be there. */
    struct Motion : EventActorLine
    {
        const EventMotion* m_pLine = nullptr; // null: that of the actor's own line, with which a cut begins
        std::string m_Name;
        float m_Seconds = 0.0f; // since it began
    };

    std::vector<EventShow> m_Parts;       // groups of parts, each once
    std::vector<EventSwitch> m_MapParts;  // each once, too
    std::vector<Motion> m_Motions;        // the first one first
    std::optional<EventAreaChange> m_Area; // the last one
    std::optional<EventFade> m_Fade;       // the same
    float m_FadeSecondsLeft = 0.0f;
};

/** @brief That of all cuts before one, from 0 on, and of the block for the whole scene until then. The text has to stay. */
EventPast FindEventPast(const EventSceneText& Text, int32_t Cut);
