#pragma once

#include <cstdint>

namespace snow
{

/**
 * @brief Ours: as long as one of these is there, somebody else than the player acts with the player's own actions. They move the camera,
 * blur and shake the picture and stop the clock, and none of that is for one who only goes along.
 */
class BuddyTurn
{
public:
    explicit BuddyTurn(bool IsOne = true) noexcept : m_Count(IsOne ? 1 : 0) { s_Depth += m_Count; }
    ~BuddyTurn(void) { s_Depth -= m_Count; }

    BuddyTurn(const BuddyTurn&) = delete;
    BuddyTurn& operator=(const BuddyTurn&) = delete;

    static bool IsOn(void) noexcept { return s_Depth > 0; }

private:
    static inline int32_t s_Depth = 0;

    int32_t m_Count;
};

} // namespace snow
