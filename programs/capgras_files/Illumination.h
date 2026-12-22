#pragma once

#include <cstdint>
#include <span>

/** @brief What CheckIllumination has seen. */
struct IlluminationCounts
{
    uint64_t m_Systems = 0;
    uint64_t m_Lightmaps = 0;
    uint64_t m_ProbeSets = 0;
    uint64_t m_Probes = 0;
    uint64_t m_UvMaps = 0;
    uint64_t m_AlbedoMaps = 0;

    void Add(const IlluminationCounts& Other)
    {
        m_Systems += Other.m_Systems;
        m_Lightmaps += Other.m_Lightmaps;
        m_ProbeSets += Other.m_ProbeSets;
        m_Probes += Other.m_Probes;
        m_UvMaps += Other.m_UvMaps;
        m_AlbedoMaps += Other.m_AlbedoMaps;
    }
};

/**
 * @brief Reads File to its last byte when it is one of the five kinds of the global illumination, told apart by their first bytes. Ours.
 * @return null when nothing is wrong or it is another kind of file.
 */
const char* CheckIllumination(std::span<const uint8_t> File, IlluminationCounts& Counted);
