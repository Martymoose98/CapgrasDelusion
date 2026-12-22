#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "enlighten/DirectInputLighting.h"
#include "enlighten/ProbeSolver.h"
#include "enlighten/RadProbeSetCore.h"
#include "enlighten/SystemDataBlock.h"
#include "enlighten/Vec128.h"

namespace Enlighten
{

/** @brief A probe near a place, and how much of the light there is its. The name is retail's (an error text). */
struct ProbeInterpolant
{
    int32_t m_ProbeSet; // its number among the sets that were asked
    int32_t m_Probe;
    float m_Weight;
};

/** @brief A set of probes that light can be taken from: where it lies, and its light. The name is retail's (an error text). */
class InterpolationInputSet
{
public:
    /** @brief 0x1407695C0 (read). @param Light of the probes and the virtual ones. It has to stay where it is. */
    InterpolationInputSet(const RadProbeSetCore& ProbeSet, std::span<const ProbeLight> Light) noexcept;

    /** @brief Whether there is something to take. */
    bool IsUsable(void) const noexcept { return m_bIsUsable; }

    /** @brief How well the set fits a place, less is better: the square of the way to its box; inside, below 0. 0x140766EB0 (read). */
    float GetFitness(Float4 Place) const noexcept;

    /**
     * @brief The probes round a place, eight at most: the corners of the smallest part of the octree with it, but for those that something
     * hides from the nearest one. 0x140765140 with 0x1407370E0 (read), without the parts for grids and loose probes, which no file has.
     * @param Weights what all weights are multiplied by.
     * @return how many were written; the lightest comes first.
     */
    size_t FindProbes(Float4 Place, float Weight, int32_t Number, std::array<ProbeInterpolant, 8>& Found) const noexcept;

    const ProbeLight& GetLight(int32_t Probe) const noexcept { return m_Light[static_cast<size_t>(Probe)]; }
    float GetOwnWeight(Float4 Place) const noexcept;

private:
    /** @brief A part of the octree: an eighth of a node. */
    struct Part
    {
        std::array<float, 3> m_Place; // in it, from 0 to 1
        std::array<uint32_t, 8> m_Corners;
        size_t m_Node = 0;
        size_t m_Octant = 0;
        uint32_t m_Level = 0;
    };

    static constexpr uint32_t kNoProbe = ~0u;

    Part FindPart(Float4 Place) const noexcept;
    uint32_t FindVisibleCorners(const Part& Found) const noexcept;
    Float4 GetWayToBox(Float4 Place) const noexcept;

    const RadProbeSetCore* m_ProbeSet;
    const ProbeOctreeHeader* m_pOctree;
    std::span<const ProbeLight> m_Light;
    bool m_bIsUsable;
    Points4 m_Axes;
    Float4 m_Center;
    Float4 m_HalfSize; // the fourth: the reach of a single probe
};

/**
 * @brief The light that probes throw on a system without a lightmap, so that it can pass it on in the next pass. The class is ours: retail
 * has a workspace and two functions, whose names follow from their error texts.
 */
class ProbeBounceWorkspace
{
public:
    /** @brief Whether the system's data says where its clusters are. */
    static bool IsPossible(const InputWorkspace& System) noexcept;

    /** @brief Finds the probes for every cluster. To be called again when the sets are others. The first half of 0x14073C0B0 (read). */
    void FindProbes(const InputWorkspace& System, std::span<const InterpolationInputSet> Sets);

    /** @brief UpdateProbeBounceBuffer in retail's error texts, 0x14073C0B0 (read), its second half. Leaves out clusters without probes. */
    void Update(const InputWorkspace& System, std::span<const InterpolationInputSet> Sets, IncidentLightingBuffer& Bounce) const noexcept;

private:
    struct Cluster
    {
        std::array<ProbeInterpolant, 8> m_Probes;
        size_t m_Count = 0;
    };

    std::vector<Cluster> m_Clusters;
};

} // namespace Enlighten
