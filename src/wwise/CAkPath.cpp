#include "wwise/CAkPath.h"

#include <algorithm>

#include "wwise/AkTypes.h"

uint32_t CAkPath::GetDuration(const AkPathVertex& Vertex) noexcept
{
    const auto Milliseconds = static_cast<uint32_t>(std::max(Vertex.m_Milliseconds, 0));

    return std::max((Milliseconds + kAkMillisecondsPerTick - 1) / kAkMillisecondsPerTick, 1u);
}

AkVector CAkPath::GetPosition(uint32_t Tick) const noexcept
{
    if (m_Vertices.empty())
    {
        return {};
    }

    uint32_t Round = 0;

    for (const AkPathVertex& Vertex : m_Vertices)
    {
        Round += GetDuration(Vertex);
    }

    uint32_t Elapsed = Tick - m_StartTick;
    Elapsed = m_bIsLooping ? Elapsed % Round : Elapsed;

    for (size_t Index = 0; Index < m_Vertices.size(); ++Index)
    {
        const bool IsLast = Index + 1 == m_Vertices.size();
        const uint32_t Duration = GetDuration(m_Vertices[Index]);

        if (Elapsed < Duration && (!IsLast || m_bIsLooping))
        {
            const AkVector& From = m_Vertices[Index].m_Position;
            const AkVector& To = m_Vertices[IsLast ? 0 : Index + 1].m_Position;

            return AkAdd(From, AkScale(AkSubtract(To, From), static_cast<float>(Elapsed) / static_cast<float>(Duration)));
        }

        Elapsed -= std::min(Elapsed, Duration);
    }

    return m_Vertices.back().m_Position;
}
