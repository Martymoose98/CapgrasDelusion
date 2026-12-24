#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "libtp/math/KMath.h"

/** @brief A turned box of the map with surroundings of its own: fog, light and sky as in a room, a tunnel. */
struct EnvironmentArea
{
    tp::K_MATH::CVector m_Center;
    tp::K_MATH::CVector m_Angles; // radians; turned about y first, then x, then z
    tp::K_MATH::CVector m_HalfSize;
    uint32_t m_Pattern = 0;       // of the map's <MAP>_env.bxon (inferred); 0 is the map's own surroundings
    float m_BlendSeconds_maybe = 0.0f;

    bool Contains(const tp::K_MATH::CVector& Point) const noexcept;
};

/**
 * @brief The areas of the map that is there. In retail they are one list of the object that also holds the places the scripts watch
 * (0x14122D440, the list at +0x7EBB0), which has no type information; the name is ours.
 */
class EnvironmentAreas
{
public:
    static constexpr uint32_t kMapPattern = 0;

    static EnvironmentAreas& GetInstance(void);

    /** @brief 0x140411D30 (read). */
    void Add(const EnvironmentArea& Area) { m_Areas.push_back(Area); }

    /**
     * @brief The area that Point is in, the first of the list if there are more; null outside of all. 0x14040F7C0 (read), which asks for
     * the player's place and hands the pattern on to the stage's surroundings.
     */
    const EnvironmentArea* Find(const tp::K_MATH::CVector& Point) const noexcept;

    /** @brief A pattern that is to come, and how long the way there takes. */
    struct Change
    {
        uint32_t m_Pattern;
        float m_Seconds;
    };

    /**
     * @brief What follows when Point comes into an area or out of one; nothing as long as that stays as it is, so that a script can choose
     * another pattern meanwhile. In retail these are callbacks for each area, which call a function of the scripts' library
     * (LIB_SNOW_ENV_CB_ADD, 0x1404115D0, read). Out of an area the way takes as long as the last one into one.
     */
    std::optional<Change> Follow(const tp::K_MATH::CVector& Point) noexcept;

    /** @brief The areas of a pattern do not count until the next change. 0x140413930 (read). */
    void Ignore(uint32_t Pattern) { m_Ignored.push_back(Pattern); }

    /** @brief All count again. In 0x1404115D0 (read). */
    void IgnoreNone(void) noexcept { m_Ignored.clear(); }

    std::span<const EnvironmentArea> GetAreas(void) const noexcept { return m_Areas; }
    void Clear(void) noexcept { *this = EnvironmentAreas(); }

private:
    std::vector<EnvironmentArea> m_Areas;
    std::vector<uint32_t> m_Ignored;    // patterns
    uint32_t m_Pattern = kMapPattern;   // of where the point was last
    float m_Seconds = 0.0f;             // of the last way into an area
};
