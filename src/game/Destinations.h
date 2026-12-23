#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "game/CActor.h"
#include "libtp/math/KMath.h"

/**
 * @brief Where the player has to go, for the maps: the scripts name a place or somebody for the story and for each quest. In retail a list
 * in the object of the story's flags (0x144348610, +0x10010); the name is ours. How many it has room for was not read.
 */
class Destinations
{
public:
    static constexpr int32_t kStory = -2; // in the place of a quest's number; the only one that the two maps of a place show

    static Destinations& GetInstance(void);

    /** @brief One for each quest: another one takes its place. 0x1403B1A30 and 0x1403B19A0 (read). */
    void Set(int32_t Quest, const tp::K_MATH::CVector& Place);
    void Set(int32_t Quest, const CActor& Whom);

    /** @brief 0x1403B10F0 (read). */
    void Reset(int32_t Quest) noexcept;

    /** @brief At the end of a map. In 0x1403B0820 (read). */
    void Clear(void) noexcept { m_All.clear(); }

    /** @brief 0x1403B0B60 with 0x1403B02C0 (read), where somebody who is gone leaves the middle of the map; here there is nothing then. */
    std::optional<tp::K_MATH::CVector> Find(int32_t Quest) const noexcept;

private:
    struct Destination
    {
        int32_t m_Quest = 0;
        tp::K_MATH::CVector m_Place;
        std::optional<CActor::Handle> m_Whom; // instead of the place
    };

    Destination& Take(int32_t Quest);

    std::vector<Destination> m_All;
};
