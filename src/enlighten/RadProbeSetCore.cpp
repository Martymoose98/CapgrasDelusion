#include "enlighten/RadProbeSetCore.h"

#include <algorithm>

namespace Enlighten
{

const char* ProbeSetFile::Load(Geo::IGeoInputStream& Stream, uint32_t Parts)
{
    struct Slot
    {
        RadDataBlock RadProbeSetCore::* m_Block;
        uint32_t m_Part;
    };

    static constexpr Slot kSlots[kBlockCount] = {
        // in the order of the file
        { &RadProbeSetCore::m_ProbeSetPrecomp, ProbeSetPart_ProbeSet },
        { &RadProbeSetCore::m_EntireProbeSetPrecomp, ProbeSetPart_EntireProbeSet },
        { &RadProbeSetCore::m_InterpolationData, ProbeSetPart_Interpolation },
        { &RadProbeSetCore::m_VisibilityData_maybe, ProbeSetPart_Visibility },
        { &RadProbeSetCore::m_ProbeSetDebugData, ProbeSetPart_Debug },
    };

    m_Core = {};

    if (Stream.ReadValue<uint32_t>() != kPrecomputedFileMagic)
    {
        return "a probe set has the wrong magic number";
    }

    if (Stream.ReadValue<uint32_t>() != kProbeSetVersion)
    {
        return "a probe set has another version";
    }

    Stream.Read(&m_Core.m_MetaData, sizeof(RadProbeSetMetaData), 1);

    for (size_t Index = 0; Index < kBlockCount; ++Index)
    {
        RadDataBlock& Block = m_Core.*kSlots[Index].m_Block;
        const auto Type = Stream.ReadValue<RadDataType>();
        const auto Version = Stream.ReadValue<uint16_t>();
        const auto Length = Stream.ReadValue<int32_t>();
        m_Bytes[Index] = {};

        if (Length < 0)
        {
            return "a probe set has a block of a negative length";
        }

        if ((Parts & kSlots[Index].m_Part) == 0)
        {
            if (!Stream.SetPosition(Stream.GetPosition() + static_cast<uint64_t>(Length)))
            {
                return "a probe set ends too early";
            }

            continue;
        }

        // Retail allocates what the file says; a damaged length must not take all of the memory.
        const uint64_t Start = Stream.GetPosition();

        if (!Stream.SetPosition(Start + static_cast<uint64_t>(Length)) || !Stream.SetPosition(Start))
        {
            return "a probe set ends too early";
        }

        m_Bytes[Index] = Geo::AlignedBytes(static_cast<size_t>(Length));
        Stream.Read(m_Bytes[Index].data(), 1, static_cast<uint64_t>(Length));
        Block = { m_Bytes[Index].empty() ? nullptr : m_Bytes[Index].data(), Length, Type, Version };
    }

    return Stream.IsOk() ? nullptr : "a probe set ends too early";
}

const char* ProbeSetFile::FindFault(void) const noexcept
{
    const RadDataBlock* const Blocks[kBlockCount] = { &m_Core.m_ProbeSetPrecomp, &m_Core.m_EntireProbeSetPrecomp,
                                                      &m_Core.m_InterpolationData, &m_Core.m_VisibilityData_maybe,
                                                      &m_Core.m_ProbeSetDebugData };

    for (const RadDataBlock* Block : Blocks)
    {
        const char* Fault = Block->m_Data != nullptr ? Enlighten::FindFault(Block->m_Type, Block->GetBytes()) : nullptr;

        if (Fault != nullptr)
        {
            return Fault;
        }
    }

    const auto* Octree = m_Core.m_InterpolationData.m_Type == RadDataType::OctreeInterpolation
                             ? m_Core.m_InterpolationData.Get<ProbeOctreeHeader>()
                             : nullptr;

    if (Octree != nullptr && (Octree->m_ProbeCount != m_Core.m_MetaData.m_NumProbes ||
                              Octree->m_ProbeCount + Octree->m_VirtualProbeCount != m_Core.m_MetaData.m_NumProbesOutput))
    {
        return "a probe set's octree has another number of probes than the set";
    }

    const RadProbeSetMetaData& Meta = m_Core.m_MetaData;
    const auto IsProbe = [&Meta](int32_t Probe) { return Probe >= 0 && Probe < Meta.m_NumProbes; };

    if (Octree != nullptr)
    {
        int32_t Known = Meta.m_NumProbes;

        // Most lie next to other virtual ones, which have to be worked out before them.
        for (const ProbeOctreeHeader::VirtualProbe& Pair : Octree->GetVirtualProbes())
        {
            if (std::min(Pair.m_First, Pair.m_Second) < 0 || std::max(Pair.m_First, Pair.m_Second) >= Known)
            {
                return "a virtual probe lies between probes that are not there yet";
            }

            ++Known;
        }
    }

    if (const auto* Set = m_Core.m_EntireProbeSetPrecomp.Get<EntireProbeSetHeader>(); Set != nullptr)
    {
        const auto HasItsProbes = [&IsProbe](const EntireProbeSetHeader::ProbeGroup& Group)
        { return std::all_of(Group.GetLists().m_Probes, Group.GetLists().m_Probes + Group.m_ProbeCount, IsProbe); };

        if (!std::ranges::all_of(Set->GetGroups(), HasItsProbes))
        {
            return "a group has probes that the set does not have";
        }
    }

    // The first coefficient is the light as a whole; the next three are the axes in some order.
    static constexpr uint8_t kAxisCount = 3;
    const auto Axes = std::span(Meta.m_CoefficientOrder).subspan(1, kAxisCount);

    if (!std::ranges::all_of(Axes, [](uint8_t Number) { return Number >= 1 && Number <= kAxisCount; }))
    {
        return "the coefficients of a probe set are in no known order";
    }

    return nullptr;
}

} // namespace Enlighten
