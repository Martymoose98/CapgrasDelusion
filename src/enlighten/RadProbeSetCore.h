#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "enlighten/GeoGuid.h"
#include "enlighten/GeoInputStream.h"
#include "enlighten/RadDataBlock.h"

namespace Enlighten
{

/** @brief The number both .system_sse and .ps_sse files begin with. 0x14071A660 and 0x140794E20 (read). */
inline constexpr uint32_t kPrecomputedFileMagic = 0xAD105174;

/**
 * @brief What a probe set is, without its lists. The first 192 bytes behind the head of a .ps_sse. The name and those of the fields
 * without "Unknown" are from retail's error texts or follow from their use; the functions named are where they were read.
 */
struct RadProbeSetMetaData
{
    static constexpr size_t kMaxCoefficients = 9;

    Geo::GeoGuid m_ProbeSetId;
    int32_t m_NumProbes;
    int32_t m_NumProbesOutput;                      // with the virtual ones; 0x14073B710
    int32_t m_ShOrder;                              // how many coefficients: 4 in all files; 0x1407791B0
    int32_t m_EnvironmentValues;                    // for each probe; 1 in all files; 0x140763500
    int32_t m_Unknown20;                            // 64 in all files
    int32_t m_Unknown24;                            // a size in bytes (inferred)
    int32_t m_RequiredWorkspaceSize;                // of the solver; 0x14077E050
    int32_t m_RequiredTemporalCoherenceBufferSize;  // four bytes for each group of probes and four more (measured); 0x14077E050
    int32_t m_Unknown30[3];                         // 16, 0, 0 in all files
    std::array<uint8_t, kMaxCoefficients> m_CoefficientOrder; // 0 to 8 in all files; 0x14073B710
    uint8_t m_Unknown45[11];
    float m_Origin[4];      // a corner of the set's cell, the fourth is 1 (measured: a multiple of the cell's size in x and z)
    float m_CellAxes[3][4]; // its three edges: 12.8, 32 or 64 long, along the axes of the world (measured)
    float m_ShAxes[3][4];   // the axes of the spherical harmonics: the world's in all files; 0x14073B710
};

static_assert(offsetof(RadProbeSetMetaData, m_CoefficientOrder) == 0x3C);
static_assert(offsetof(RadProbeSetMetaData, m_Origin) == 0x50);
static_assert(sizeof(RadProbeSetMetaData) == 192);

/** @brief The blocks a caller of ReadRadProbeSetCore can ask for. The values are retail's (0x14071A660, 0x140738A30, read). */
enum ProbeSetParts : uint32_t
{
    ProbeSetPart_ProbeSet = 1,
    ProbeSetPart_Interpolation = 2,
    ProbeSetPart_Visibility = 4,
    ProbeSetPart_EntireProbeSet = 8,
    ProbeSetPart_Debug = 16,

    ProbeSetPart_All = 31,
};

/** @brief What tp::gi asks for: 14, so the lists of single probes and the numbers for debugging stay out of memory (0x14071B5B0, read). */
inline constexpr uint32_t kProbeSetPartsOfTheGame = ProbeSetPart_Interpolation | ProbeSetPart_Visibility | ProbeSetPart_EntireProbeSet;

/** @brief A set of light probes: a cell of the level. 272 bytes, as in retail. The name is retail's. */
struct RadProbeSetCore
{
    RadProbeSetMetaData m_MetaData;
    RadDataBlock m_ProbeSetPrecomp;
    RadDataBlock m_EntireProbeSetPrecomp;
    RadDataBlock m_InterpolationData;
    RadDataBlock m_VisibilityData_maybe;
    RadDataBlock m_ProbeSetDebugData;
};

static_assert(sizeof(RadProbeSetCore) == 272);

/** @brief A loaded .ps_sse: the core and the bytes its blocks point into. Ours; retail allocates every block by itself. */
class ProbeSetFile
{
public:
    ProbeSetFile(void) = default;
    ProbeSetFile(ProbeSetFile&&) = default;
    ProbeSetFile& operator=(ProbeSetFile&&) = default;

    /**
     * @brief Reads magic, version 40, the meta data and those of the five blocks that Parts names. 0x14071A660 with 0x14071A5D0 and
     * 0x14071A510 (read).
     * @return null, or what is wrong.
     */
    const char* Load(Geo::IGeoInputStream& Stream, uint32_t Parts = kProbeSetPartsOfTheGame);

    /** @brief Holds every loaded block against its layout and the meta data. Ours. @return null, or what is wrong. */
    const char* FindFault(void) const noexcept;

    const RadProbeSetCore& GetCore(void) const noexcept { return m_Core; }

private:
    static constexpr size_t kBlockCount = 5;

    RadProbeSetCore m_Core{};
    std::array<Geo::AlignedBytes, kBlockCount> m_Bytes;
};

} // namespace Enlighten
