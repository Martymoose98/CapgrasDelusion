#pragma once

#include <array>
#include <bitset>
#include <cstdint>

/**
 * @brief What the scripts remember of the story: flags and small counters, all by their numbers. Retail has two sets, the one of 2010 and
 * one for what the new version added, both in the part of the memory that goes into the save. It has no type information; the name is ours.
 */
class GameFlags
{
public:
    enum class Set : uint8_t
    {
        Game = 0, // flags at 0x144374F20, counters at 0x144375020
        Snow = 1, // flags at 0x144375650, counters at 0x144375750
        Count = 2,
    };

    static constexpr int32_t kFlagCount = 2048;
    static constexpr int32_t kCounterCount = 256;

    static GameFlags& GetInstance(void);

    /** @brief A number that is too high is never on. 0x1403B0B90 and 0x1403B0CF0 (read). */
    bool IsOn(Set Which, int32_t Flag) const noexcept;

    /**
     * @brief 0x1403B0240, 0x1403B1CC0, 0x1403B0210 and 0x1403B1C90 (read). When a flag goes on that was off, retail also looks whether a
     * quest goes on with it (0x1403B9930), which is not built.
     */
    void SetOn(Set Which, int32_t Flag, bool IsOn) noexcept;

    /** @brief 0 for a number that is too high. 0x1403B03F0 and 0x1403B06A0 (read). */
    int32_t GetCounter(Set Which, int32_t Counter) const noexcept;

    /** @brief One byte each: 256 is 0 again. 0x1403B1270 and 0x1403B18D0 (read). */
    void SetCounter(Set Which, int32_t Counter, int32_t Value) noexcept;

    /** @brief A new game. */
    void Clear(void) noexcept { m_Sets = {}; }

private:
    struct Values
    {
        std::bitset<kFlagCount> m_Flags;
        std::array<uint8_t, kCounterCount> m_Counters = {};
    };

    std::array<Values, static_cast<size_t>(Set::Count)> m_Sets;
};
