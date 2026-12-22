#pragma once

#include <cstdint>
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

    std::span<const EnvironmentArea> GetAreas(void) const noexcept { return m_Areas; }
    void Clear(void) noexcept { m_Areas.clear(); }

private:
    std::vector<EnvironmentArea> m_Areas;
};
