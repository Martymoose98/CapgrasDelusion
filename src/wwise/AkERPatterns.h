#pragma once

#include <cstdint>
#include <string>
#include <vector>

/** @brief One early reflection: when a wall sends the sound back, and how strongly. */
struct AkERTap
{
    float m_Time; // milliseconds
    float m_Gain;
};

/** @brief The early reflections of a room, for the left and the right ear, the first ones first. */
struct AkERPattern
{
    std::vector<AkERTap> m_Left;
    std::vector<AkERTap> m_Right;
};

/**
 * @brief The rooms that RoomVerb knows. They are not in this repository: they are read out of the player's own copy of the game's program,
 * where the linker put them (31 of them, a table at 0x140D38F90, read).
 */
class AkERPatternMgr
{
public:
    /** @brief False with a line in the log when the program cannot be read or has no such table. */
    bool Load(const std::string& ProgramPath);

    /** @brief Ours, for tests: one more room, without a program. */
    void Add(AkERPattern Pattern) { m_Patterns.push_back(std::move(Pattern)); }

    /** @brief Null when there is none of that number. */
    const AkERPattern* Find(uint32_t Number) const noexcept { return Number < m_Patterns.size() ? &m_Patterns[Number] : nullptr; }
    size_t GetCount(void) const noexcept { return m_Patterns.size(); }

private:
    std::vector<AkERPattern> m_Patterns;
};
