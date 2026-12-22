#include "Illumination.h"

#include <cstring>

#include "enlighten/GeoInputStream.h"
#include "enlighten/RadProbeSetCore.h"
#include "enlighten/SystemDataBlock.h"
#include "libtp/gi/AlbedoMap.h"
#include "libtp/gi/LightmapUvMap.h"

/** @brief The two kinds of precomputed data begin alike; the word behind the magic number is each one's own version. */
static const char* CheckPrecomputed(std::span<const uint8_t> File, uint32_t Version, IlluminationCounts& Counted)
{
    Geo::GeoMemoryStream Stream(File);
    const char* Problem = nullptr;

    if (Version == Enlighten::kProbeSetVersion)
    {
        Enlighten::ProbeSetFile Probes;
        Problem = Probes.Load(Stream, Enlighten::ProbeSetPart_All);
        Problem = Problem != nullptr ? Problem : Probes.FindFault();

        ++Counted.m_ProbeSets;
        Counted.m_Probes += static_cast<uint64_t>(Probes.GetCore().m_MetaData.m_NumProbes);
    }
    else
    {
        Enlighten::SystemDataBlock System;
        Problem = System.Load(Stream);
        Problem = Problem != nullptr ? Problem : System.FindFault();

        ++Counted.m_Systems;
        Counted.m_Lightmaps += System.GetRadSystemCore(0) != nullptr ? 1 : 0;
    }

    if (Problem == nullptr && !Stream.IsAtEnd())
    {
        return "a file of precomputed lighting goes on behind its last block";
    }

    return Problem;
}

const char* CheckIllumination(std::span<const uint8_t> File, IlluminationCounts& Counted)
{
    uint32_t Head[2] = {};

    if (File.size() < sizeof(Head))
    {
        return nullptr;
    }

    memcpy(Head, File.data(), sizeof(Head));

    switch (Head[0])
    {
    case Enlighten::kPrecomputedFileMagic:
        return CheckPrecomputed(File, Head[1], Counted);
    case tp::gi::LightmapUvMap::kMagic:
        ++Counted.m_UvMaps;
        return tp::gi::LightmapUvMap::Open(File) != nullptr ? nullptr : "a map of lightmap UVs is damaged";
    case tp::gi::AlbedoMap::kMagic:
        ++Counted.m_AlbedoMaps;
        return tp::gi::AlbedoMap::Open(File) != nullptr ? nullptr : "an albedo map is damaged";
    default:
        return nullptr;
    }
}
