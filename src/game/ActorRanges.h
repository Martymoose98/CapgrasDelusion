#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <vector>

#include "game/CActor.h"

/**
 * @brief Tells scripts when somebody comes near to somebody else, and when they are far again. In retail a part of what the enemies' ways
 * are in as well (0x14115AA80, inside of the object at 0x14112D4B0); the name is ours.
 */
class ActorRanges
{
public:
    static constexpr size_t kPairs = 8; // that can wait at once

    /** @brief A distance on the ground, and the function that is called with 1 when it is crossed to the inside, with 2 to the outside. */
    struct Limit
    {
        float m_Distance = 0.0f; // metres; below 0 for none
        std::string m_Function;
    };

    using Limits = std::array<Limit, 2>;

    static ActorRanges& GetInstance(void);

    /** @brief 0x1402AA760 (read). @return false when there is no room */
    bool Add(const CActor& Whose, const CActor& Other, const Limits& New);

    /** @brief All pairs whose first one it is. 0x1402ABBC0 (read). */
    void Remove(const CActor& Whose) noexcept;

    /** @brief 0x1402AB2E0 with 0x1402AB430 (read). A pair is forgotten when one of the two is gone or dead. */
    void Update(void);

    void Clear(void) noexcept { m_Pairs.clear(); }
    size_t GetCount(void) const noexcept { return m_Pairs.size(); }

private:
    enum class Side
    {
        Unknown, // the first time it only looks
        Inside,
        Outside,
    };

    struct Pair
    {
        CActor::Handle m_Whose;
        CActor::Handle m_Other;
        Limits m_Limits;
        std::array<Side, std::tuple_size_v<Limits>> m_Sides = {};
    };

    /** @return false when it is to be forgotten */
    static bool Look(Pair& Which);

    std::vector<Pair> m_Pairs;
};
