#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "game/CAudioMan.h"
#include "libtp/math/KMath.h"

/**
 * @brief The lines of a level that sounds lie along: brooks, mostly. A file "CPFd" (0x140408DE0, read) of points that name their
 * neighbours. The PACK snow/path/ai_path_all has up to three for a map, and the third is the one for sounds: <map>_ai_path002.scrl
 * (inferred: retail takes the map's number 2, 0x140421710). Eight maps have it.
 */
class PathGraph
{
public:
    struct Point
    {
        tp::K_MATH::CVector m_Position;
        int32_t m_Number = 0; // by which a script asks for the line that begins here
        std::vector<uint32_t> m_Neighbours;
    };

    /** @brief A stretch between two points, and the place on it that is nearest to somebody. */
    struct Stretch
    {
        std::pair<uint32_t, uint32_t> m_Points; // the smaller first
        tp::K_MATH::CVector m_Nearest;
        float m_Distance = 0.0f;
    };

    /** @brief Empty when the bytes are no such file. */
    static PathGraph Read(std::span<const uint8_t> Bytes);

    bool IsEmpty(void) const noexcept { return m_Points.empty(); }
    bool HasLine(int32_t Number) const noexcept;

    /** @brief The Count stretches nearest to a place, the nearest first, of all that hang together with a line. 0x140421350 (read). */
    std::vector<Stretch> FindNearest(int32_t Number, const tp::K_MATH::CVector& Place, size_t Count) const;

private:
    std::vector<Point> m_Points;
};

/**
 * @brief A sound that lies along a line: up to Count emitters, each on one of the nearest stretches, where that is nearest to the listener.
 * CScriptPointSound (class name from RTTI, vtable 0x140BA8A18): 0x140421710 and 0x140420D10 (read).
 */
class PathSound
{
public:
    /** @param FirstNumber of the effect; the next emitter has the next number */
    PathSound(int32_t Line, uint32_t FirstNumber, size_t Count) : m_Line(Line), m_FirstNumber(FirstNumber), m_Emitters(Count)
    {
        for (size_t Index = 0; Index < Count; ++Index)
        {
            m_Emitters[Index].m_Number = FirstNumber + static_cast<uint32_t>(Index);
        }
    }

    int32_t GetLine(void) const noexcept { return m_Line; }
    uint32_t GetFirstNumber(void) const noexcept { return m_FirstNumber; }
    void Update(const PathGraph& Graph, const tp::K_MATH::CVector& Listener);

    /** @brief At once: 0x1404215A0 asks for a fade of -1 seconds (read). */
    void Stop(void);

private:
    struct Emitter
    {
        uint32_t m_Number = 0;
        SoundHandle m_Sound;
        std::optional<std::pair<uint32_t, uint32_t>> m_Stretch;
    };

    int32_t m_Line;
    uint32_t m_FirstNumber;
    std::vector<Emitter> m_Emitters;
};
