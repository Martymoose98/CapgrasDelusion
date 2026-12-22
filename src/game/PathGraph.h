#pragma once

#include <cstdint>
#include <functional>
#include <span>
#include <utility>
#include <vector>

#include "libtp/math/KMath.h"

/**
 * @brief Points that name their neighbours: a file "CPFd" (0x140408DE0, read), by which people and enemies find their way through a level,
 * and along which sounds lie. MapPaths has those of the level.
 */
class PathGraph
{
public:
    struct Point
    {
        tp::K_MATH::CVector m_Position;
        float m_Radius = 0.0f; // from how near somebody is there; between two points it is as wide as they are
        int32_t m_Number = 0;  // by which a script asks for the line that begins here
        std::vector<uint32_t> m_Neighbours;
    };

    /** @brief A stretch between two points, and the place on it that is nearest to somebody. */
    struct Stretch
    {
        std::pair<uint32_t, uint32_t> m_Points; // the smaller first
        tp::K_MATH::CVector m_Nearest;
        float m_Distance = 0.0f;
    };

    /** @brief Whether nothing stands between two places. */
    using IsFree = std::function<bool(const tp::K_MATH::CVector&, const tp::K_MATH::CVector&)>;

    /** @brief Empty when the bytes are no such file. */
    static PathGraph Read(std::span<const uint8_t> Bytes);

    bool IsEmpty(void) const noexcept { return m_Points.empty(); }
    const std::vector<Point>& GetPoints(void) const noexcept { return m_Points; }
    bool HasLine(int32_t Number) const noexcept;

    /** @brief The Count stretches nearest to a place, the nearest first, of all that hang together with a line. 0x140421350 (read). */
    std::vector<Stretch> FindNearest(int32_t Number, const tp::K_MATH::CVector& Place, size_t Count) const;

    /**
     * @brief The points on the shortest way to one of them, that one last. It begins with a stretch on which somebody at Place can go: the
     * nearest of five that is free, else the nearest. Empty if there is no way, or none to go. 0x1402ADF10 with 0x1402AD440 (read).
     */
    std::vector<uint32_t> FindWay(const tp::K_MATH::CVector& Place, uint32_t Goal, const IsFree& Free) const;

private:
    Stretch Measure(uint32_t From, uint32_t To, const tp::K_MATH::CVector& Place) const noexcept;

    /** @brief The nearest stretches of the whole net, the nearest first. 0x1402AC6F0 (read). */
    std::vector<Stretch> FindNearestOfAll(const tp::K_MATH::CVector& Place) const;

    /** @brief The shortest way from one point to another over the ground. Empty if there is none. 0x1402ACBC0 (read): A*. */
    std::vector<uint32_t> FindWayBetween(uint32_t Start, uint32_t Goal) const;

    std::vector<Point> m_Points;
};
