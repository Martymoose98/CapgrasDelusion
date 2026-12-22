#include "enlighten/ProbeSolver.h"

#include <algorithm>
#include <cstring>

#include "capgras/Log.h"
#include "enlighten/LightList.h"
#include "enlighten/SolverParts.h"

namespace Enlighten
{

// ---- the directions ------------------------------------------------------------------------------------------------

DirectionPalette::DirectionPalette(const RadProbeSetMetaData& ProbeSet) noexcept : m_CoefficientOrder(ProbeSet.m_CoefficientOrder)
{
    memcpy(m_Axes, ProbeSet.m_ShAxes, sizeof(m_Axes));

    // Each lane is the direction along one of the axes.
    const Points4 Axes = Points4::Transpose(_mm_loadu_ps(m_Axes[0]), _mm_loadu_ps(m_Axes[1]), _mm_loadu_ps(m_Axes[2]), Float4::Zero());

    const auto Directions = GetSolverDirections();

    for (size_t Index = 0; Index < Directions.size(); ++Index)
    {
        const Float4 Direction = Directions[Index];
        const Float4 Turned = Direction.Splat<0>() * Axes.m_X + Direction.Splat<1>() * Axes.m_Y + Direction.Splat<2>() * Axes.m_Z;
        alignas(16) float Lanes[4];
        _mm_store_ps(Lanes, Turned);

        // The first coefficient is the same for all directions; the numbers of the others count from 1.
        m_Directions[Index] =
            Float4(1.0f, Lanes[m_CoefficientOrder[1] - 1], Lanes[m_CoefficientOrder[2] - 1], Lanes[m_CoefficientOrder[3] - 1]);
    }
}

bool DirectionPalette::IsFor(const RadProbeSetMetaData& ProbeSet) const noexcept
{
    static constexpr size_t kAxisLanes = 3;
    bool bIsSame = m_CoefficientOrder == ProbeSet.m_CoefficientOrder;

    for (size_t Axis = 0; Axis < std::size(m_Axes); ++Axis)
    {
        bIsSame = bIsSame && std::equal(m_Axes[Axis], m_Axes[Axis] + kAxisLanes, ProbeSet.m_ShAxes[Axis]);
    }

    return bIsSame;
}

// ---- a group of probes ---------------------------------------------------------------------------------------------

/**
 * @brief Collects the light of a group's clusters, each times how much it counts.
 * @return the sum of it; in the fourth lane, how much of it is new since the last solve.
 */
static Float4 GatherClusters(const EntireProbeSetHeader::ProbeGroup& Group, const EntireProbeSetHeader::GroupLists& Lists,
                             const InputLightingBuffer* const* Inputs, Points4* Clusters) noexcept
{
    Float4 Total = Float4::Zero();
    size_t Cluster = 0;

    for (size_t System = 0; System < Group.m_SystemCount; ++System)
    {
        const InputLightingBuffer* Input = Inputs[System];
        const size_t End = Cluster + Lists.m_ClustersOfSystem[System];
        Float4 Sum = Float4::Zero();

        for (; Cluster < End; ++Cluster)
        {
            Clusters[Cluster] = Points4::Splat(Float4::Zero());

            if (Input != nullptr)
            {
                const float Scale = static_cast<float>(Lists.m_ClusterScales[Cluster]) * kClusterWeightScale;
                const Float4 Light =
                    Float4::Splat(Scale) * LoadLightValue(Input->GetValues(), Lists.m_Clusters[Cluster], Input->m_Precision);
                Clusters[Cluster] = Points4::Splat(Light);
                Sum = Sum + Light;
            }
        }

        if (Input != nullptr)
        {
            Total = Total + (Input->m_Unknown18 != 0 ? KeepXyz(Sum) : Sum);
        }
    }

    const size_t Whole = (Cluster + kClustersAtOnce - 1) / kClustersAtOnce * kClustersAtOnce;
    std::fill(Clusters + Cluster, Clusters + Whole, Points4::Splat(Float4::Zero()));

    return Total;
}

/** @brief The light of one probe. The order of the sum is that of the unpacked weights: the result is the same as retail's to the bit. */
static void SolveProbe(std::span<const Points4> Clusters, const uint8_t* Weights, const uint8_t* Directions,
                       const DirectionPalette& Palette, ProbeLight& Output) noexcept
{
    Points4 Sum = Points4::Splat(Float4::Zero());

    for (size_t Block = 0; Block < Clusters.size(); Block += kClustersAtOnce)
    {
        const UnpackedWeights Unpacked(Weights);
        Weights += kClustersAtOnce / 2;

        const auto Add = [&]<int Lane>(size_t Part)
        {
            const size_t Cluster = Block + GetFirstOfPart(Part) + 2 * Lane;
            const Float4 Harmonics = Palette[Directions[Cluster]] * Unpacked.m_Parts[Part].Splat<Lane>();
            const Points4& Light = Clusters[Cluster];

            Sum.m_X = Sum.m_X + Harmonics * Light.m_X;
            Sum.m_Y = Sum.m_Y + Harmonics * Light.m_Y;
            Sum.m_Z = Sum.m_Z + Harmonics * Light.m_Z;
        };

        for (size_t Part = 0; Part < std::size(Unpacked.m_Parts); ++Part)
        {
            Add.template operator()<0>(Part);
            Add.template operator()<1>(Part);
            Add.template operator()<2>(Part);
            Add.template operator()<3>(Part);
        }
    }

    _mm_store_ps(Output.m_Coefficients[0], Sum.m_X);
    _mm_store_ps(Output.m_Coefficients[1], Sum.m_Y);
    _mm_store_ps(Output.m_Coefficients[2], Sum.m_Z);
}

/**
 * @brief Adds up what has changed on a group, and says whether that is enough to solve it again. Not quite the lightmap's: a solved group
 * goes back to 0, since nothing waits for it here, and a solve without a threshold leaves the number as it is.
 */
static bool HasChangedEnough(Float4 GroupLight, float& Changed, float Threshold, float LeastLight) noexcept
{
    if (!(Threshold > 0.0f))
    {
        return true;
    }

    Changed += GroupLight.Splat<3>().GetX();

    if (!(Changed / (GetMeanColour(GroupLight) + LeastLight) >= Threshold))
    {
        return false;
    }

    Changed = 0.0f;

    return true;
}

// ---- the whole set -------------------------------------------------------------------------------------------------

static const EntireProbeSetHeader* GetEntireSet(const RadProbeSetCore& ProbeSet) noexcept
{
    const auto* Set = ProbeSet.m_EntireProbeSetPrecomp.Get<EntireProbeSetHeader>();

    return Set != nullptr && Set->m_Signature == kProbeSetSignature && Set->m_Version == kProbeSetVersion ? Set : nullptr;
}

/** @brief The clusters of the largest group, filled up to whole blocks. */
static size_t GetMostClusters(const EntireProbeSetHeader& Set) noexcept
{
    size_t Most = 0;

    for (const EntireProbeSetHeader::ProbeGroup& Group : Set.GetGroups())
    {
        Most = std::max<size_t>(Most, Group.m_ClusterCount);
    }

    return (Most + kClustersAtOnce - 1) / kClustersAtOnce * kClustersAtOnce;
}

/** @brief The probes between two others: 0x140731810 with 0x140737EC0, 0x140738020 and 0x140731590 (read), for the finest level. */
static void FillVirtualProbes(const RadProbeSetCore& ProbeSet, std::span<ProbeLight> Output) noexcept
{
    const auto* Octree = ProbeSet.m_InterpolationData.m_Type == RadDataType::OctreeInterpolation
                             ? ProbeSet.m_InterpolationData.Get<ProbeOctreeHeader>()
                             : nullptr;

    if (Octree == nullptr)
    {
        return;
    }

    const Float4 Half = Float4::Splat(0.5f);
    ProbeLight* Virtual = Output.data() + ProbeSet.m_MetaData.m_NumProbes;

    for (const ProbeOctreeHeader::VirtualProbe& Pair : Octree->GetVirtualProbes())
    {
        const ProbeLight& First = Output[Pair.m_First];
        const ProbeLight& Second = Output[Pair.m_Second];

        for (size_t Colour = 0; Colour < ProbeLight::kColourCount; ++Colour)
        {
            const Float4 Sum = Float4::Load(First.m_Coefficients[Colour]) + Float4::Load(Second.m_Coefficients[Colour]);
            _mm_store_ps(Virtual->m_Coefficients[Colour], Sum * Half);
        }

        ++Virtual;
    }
}

size_t GetProbeHistoryCount(const RadProbeSetCore& ProbeSet) noexcept
{
    const EntireProbeSetHeader* Set = GetEntireSet(ProbeSet);

    return Set != nullptr ? static_cast<size_t>(Set->m_GroupCount) + 1 : 0;
}

size_t GetProbeScratchSize(const RadProbeSetCore& ProbeSet) noexcept
{
    const EntireProbeSetHeader* Set = GetEntireSet(ProbeSet);

    if (Set == nullptr)
    {
        return 0;
    }

    return ScratchMemory::GetSize<const InputLightingBuffer*>(static_cast<size_t>(Set->m_SystemCount)) +
           ScratchMemory::GetSize<Points4>(GetMostClusters(*Set));
}

const char* SolveEntireProbeSet(const EntireProbeSetTask& Task, std::span<uint8_t> Scratch, uint32_t& SolvedProbes) noexcept
{
    static constexpr float kSolveAll = -1.0f;
    static constexpr float kLeastLightScale = 1.0f / 128.0f; // 127 in the lightmap's solver
    const EntireProbeSetHeader* Set = Task.m_CoreProbeSet != nullptr ? GetEntireSet(*Task.m_CoreProbeSet) : nullptr;
    SolvedProbes = 0;

    if (Set == nullptr || Task.m_DirectionPalette == nullptr ||
        Task.m_Output.size() < static_cast<size_t>(Task.m_CoreProbeSet->m_MetaData.m_NumProbesOutput) ||
        Task.m_InputLighting.size() < static_cast<size_t>(Set->m_SystemCount) ||
        Task.m_History.size() < GetProbeHistoryCount(*Task.m_CoreProbeSet))
    {
        return "a part of the task is missing";
    }

    if (Task.m_CoreProbeSet->m_MetaData.m_ShOrder != static_cast<int32_t>(ProbeLight::kCoefficientCount))
    {
        capgras::NotBuilt(0x1407337B0, "probes with spherical harmonics of the second order"); // no file has them (measured)

        return "the probes are of an order that is not built";
    }

    if (!Task.m_DirectionPalette->IsFor(Task.m_CoreProbeSet->m_MetaData))
    {
        return "the directions are for other axes than the probe set's";
    }

    ScratchMemory Memory(Scratch);
    auto* Inputs = Memory.Take<const InputLightingBuffer*>(static_cast<size_t>(Set->m_SystemCount));
    auto* Clusters = Memory.Take<Points4>(GetMostClusters(*Set));

    if (Inputs == nullptr || Clusters == nullptr)
    {
        return "too little scratch memory";
    }

    if (const char* Fault = FindInputs(Set->GetSystems(), Set->GetInputSizes(), Task.m_InputLighting, Task.m_Environment, Inputs);
        Fault != nullptr)
    {
        return Fault;
    }

    float Threshold = Task.m_CoherenceThreshold;

    // Asked only with a threshold, so a set that is always solved whole keeps an old hash.
    if (Threshold > 0.0f && !UpdateInputHash({ Inputs, static_cast<size_t>(Set->m_SystemCount) }, Task.m_History[Set->GetGroups().size()]))
    {
        Threshold = kSolveAll;
    }

    const float LeastLight = Task.m_LeastLight * kLeastLightScale;
    size_t GroupIndex = 0;

    for (const EntireProbeSetHeader::ProbeGroup& Group : Set->GetGroups())
    {
        const EntireProbeSetHeader::GroupLists Lists = Group.GetLists();
        const Float4 GroupLight = GatherClusters(Group, Lists, Inputs, Clusters);

        if (!HasChangedEnough(GroupLight, Task.m_History[GroupIndex++], Threshold, LeastLight))
        {
            continue;
        }

        const size_t WeightBytes = (Group.m_ClusterCount + size_t{ 1 }) / 2;
        const size_t Whole = (Group.m_ClusterCount + kClustersAtOnce - 1) / kClustersAtOnce * kClustersAtOnce;

        for (size_t Probe = 0; Probe < Group.m_ProbeCount; ++Probe)
        {
            SolveProbe({ Clusters, Whole }, Lists.m_Weights + Probe * WeightBytes, Lists.m_Directions + Probe * Group.m_ClusterCount,
                       *Task.m_DirectionPalette, Task.m_Output[Lists.m_Probes[Probe]]);
        }

        SolvedProbes += Group.m_ProbeCount;
    }

    FillVirtualProbes(*Task.m_CoreProbeSet, Task.m_Output);

    return nullptr;
}

} // namespace Enlighten
