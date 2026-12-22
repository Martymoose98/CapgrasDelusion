#pragma once

#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "game/CAudioMan.h"
#include "game/PathGraph.h"
#include "libtp/math/KMath.h"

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
