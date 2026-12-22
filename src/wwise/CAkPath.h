#pragma once

#include <cstdint>
#include <vector>

#include "wwise/AkTransform.h"

/** @brief A point of a path, and how long the way to the next one takes. */
struct AkPathVertex
{
    AkVector m_Position;
    int32_t m_Milliseconds = 0;
};

/**
 * @brief A way that a sound goes by itself, around the object that it is on. After Wwise's class of that name (0x140A06750 and 0x140A06FE0,
 * read). One sound of the game has one, a single way without chance in it, that goes round and round.
 */
class CAkPath
{
public:
    CAkPath(const std::vector<AkPathVertex>& Vertices, bool IsLooping, uint32_t StartTick) noexcept
        : m_Vertices(Vertices), m_bIsLooping(IsLooping), m_StartTick(StartTick)
    {
    }

    /** @brief In a line from point to point. From the last one it goes back to the first, or stays there. */
    AkVector GetPosition(uint32_t Tick) const noexcept;

private:
    /** @brief Whole ticks, one at least. */
    static uint32_t GetDuration(const AkPathVertex& Vertex) noexcept;

    const std::vector<AkPathVertex>& m_Vertices;
    bool m_bIsLooping;
    uint32_t m_StartTick;
};
