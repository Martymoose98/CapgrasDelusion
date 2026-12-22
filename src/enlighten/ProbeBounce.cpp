#include "enlighten/ProbeBounce.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

#include "enlighten/SolverParts.h"

namespace Enlighten
{

/** @brief The length of a vector is taken as it is below this. 0x145144BE0 and 0x1451414B0 (read). */
static constexpr float kLeastLengthSquared = 1.0e-35f;

/** @brief Made as long as 1, but for one without a length; the fourth lane stays. Inline in 0x1407695C0 and 0x14073C0B0 (read). */
static Float4 Normalise(Float4 Value) noexcept
{
    const Float4 LengthSquared = LengthSquared3(Value);
    const Float4 Scaled = InverseSquareRoot(LengthSquared) * Value & IsLess(Float4::Splat(kLeastLengthSquared), LengthSquared);

    return Select(MaskXyz(), Scaled, Value);
}

// ---- a set of probes -----------------------------------------------------------------------------------------------

InterpolationInputSet::InterpolationInputSet(const RadProbeSetCore& ProbeSet, std::span<const ProbeLight> Light) noexcept
    : m_ProbeSet(&ProbeSet), m_pOctree(ProbeSet.m_InterpolationData.Get<ProbeOctreeHeader>()), m_Light(Light)
{
    static constexpr float kThird = 0.33333299f; // retail's

    const RadProbeSetMetaData& Meta = ProbeSet.m_MetaData;
    const Float4 Half = Float4::Splat(0.5f);
    const Float4 Edges[] = { _mm_loadu_ps(Meta.m_CellAxes[0]), _mm_loadu_ps(Meta.m_CellAxes[1]), _mm_loadu_ps(Meta.m_CellAxes[2]) };
    m_bIsUsable = m_pOctree != nullptr && ProbeSet.m_InterpolationData.m_Type == RadDataType::OctreeInterpolation && Meta.m_NumProbes > 0;

    m_Center = Edges[0] * Half + _mm_loadu_ps(Meta.m_Origin) + Edges[1] * Half + Half * Edges[2];
    m_Axes = Points4::Transpose(Normalise(Edges[0]), Normalise(Edges[1]), Normalise(Edges[2]), Float4::Zero());

    const float Width = SquareRoot(LengthSquared3(Edges[0])).GetX();
    const float Height = SquareRoot(LengthSquared3(Edges[1])).GetX();
    const float Depth = SquareRoot(LengthSquared3(Edges[2])).GetX();

    // A ball as large as the space that each probe has.
    const float SpaceOfProbe = Height * Width * Depth / static_cast<float>(std::max(Meta.m_NumProbesOutput, 1));
    static constexpr float kCubedRadiusOfBall = 3.0f / (4.0f * std::numbers::pi_v<float>);
    m_HalfSize = Float4(Width * 0.5f, Height * 0.5f, Depth * 0.5f, powf(SpaceOfProbe * kCubedRadiusOfBall, kThird));
}

/** @brief How far a place is from the box along each of its axes, 0 inside. */
Float4 InterpolationInputSet::GetWayToBox(Float4 Place) const noexcept
{
    const Float4 Offset = Place - m_Center;
    const Float4 AlongAxes = Offset.Splat<1>() * m_Axes.m_Y + Offset.Splat<0>() * m_Axes.m_X + Offset.Splat<2>() * m_Axes.m_Z;

    return Max(Absolute(AlongAxes) - m_HalfSize, Float4::Zero());
}

float InterpolationInputSet::GetFitness(Float4 Place) const noexcept
{
    const float DistanceSquared = LengthSquared3(GetWayToBox(Place)).GetX();

    if (DistanceSquared > 0.0f)
    {
        return DistanceSquared;
    }

    // Of two sets that both have the place, the one with the larger part has the better detail there.
    return static_cast<float>(-1 << FindPart(Place).m_Level) / m_ProbeSet->m_MetaData.m_CellAxes[0][0];
}

/** @brief FindProbeSetOctreeNode in retail's error texts, 0x1407370E0 (read), for all levels. */
InterpolationInputSet::Part InterpolationInputSet::FindPart(Float4 Place) const noexcept
{
    static constexpr int kMostSteps = 6;
    static constexpr uint32_t kLevelBits = 4;
    static constexpr uint32_t kNoLevel = 15;
    static constexpr uint32_t kProbesPerRow = 3;
    static constexpr size_t kCornerOffsets[] = { 0, 1, 3, 4, 9, 10, 12, 13 }; // in a block of 3 by 3 by 3

    const RadProbeSetMetaData& Meta = m_ProbeSet->m_MetaData;
    const Float4 Scale = Float4::Splat(1.0f / Meta.m_CellAxes[0][0]);
    Float4 Inside = (Place - Select(MaskXyz(), _mm_loadu_ps(Meta.m_Origin), Float4::Splat(1.0f))) * Scale;
    Part Found;

    const auto SetPlace = [&Found](Float4 Value)
    {
        alignas(16) float Lanes[4];
        _mm_store_ps(Lanes, Value);
        std::copy_n(Lanes, Found.m_Place.size(), Found.m_Place.begin());
    };

    const std::span<const ProbeOctreeHeader::Node> Nodes = m_pOctree->GetNodes();

    if (Nodes.empty())
    {
        SetPlace(Inside);
        std::ranges::transform(kCornerOffsets, Found.m_Corners.begin(),
                               [Probes = m_pOctree->GetRootProbes()](size_t Offset) { return Probes[Offset]; });

        return Found;
    }

    size_t Node = 0;

    for (int Step = 1;; ++Step)
    {
        const Float4 Side = Float4::Splat(1.0f) & IsLess(Float4::Splat(0.5f), Inside);
        const auto Octant = static_cast<size_t>(_mm_movemask_ps(IsLess(Float4::Splat(0.5f), Inside)) & 0b111);
        const ProbeOctreeHeader::Node& Current = Nodes[Node];
        const uint32_t Level = Node == 0 ? 0 : Current.m_PartLevels >> (kLevelBits * Octant) & kNoLevel;
        Inside = Inside + Inside - Side;

        if (Level != kNoLevel)
        {
            const size_t First = (Octant & 1) + kProbesPerRow * ((Octant >> 1 & 1) + kProbesPerRow * (Octant >> 2));
            Found.m_Node = Node;
            Found.m_Octant = Octant;
            Found.m_Level = Level;
            SetPlace(Inside);
            std::ranges::transform(kCornerOffsets, Found.m_Corners.begin(),
                                   [&Current, First](size_t Offset) { return Current.m_Probes[First + Offset]; });
        }

        if (Current.m_Children[Octant] == ProbeOctreeHeader::Node::kNoChild || Step == kMostSteps)
        {
            return Found;
        }

        Node += Current.m_Children[Octant];
    }
}

/** @brief A bit for each corner. Walls may stand between them: then those count that the nearest one sees. In 0x140765140 (read). */
uint32_t InterpolationInputSet::FindVisibleCorners(const Part& Found) const noexcept
{
    static constexpr uint32_t kAllCorners = 0xFF;
    static constexpr float kReachPerStep = 0.0067923525f; // about sqrt(3) / 255: the longest way in a part, in steps
    static constexpr float kFar = std::numeric_limits<float>::max();
    static constexpr int kCornerCount = 8;

    const auto* Visibility = m_ProbeSet->m_VisibilityData_maybe.Get<ProbeVisibilityHeader>();

    if (Visibility == nullptr || m_pOctree->m_NodeCount == 0)
    {
        return kAllCorners;
    }

    const ProbeVisibilityHeader::Octant& Octant = Visibility->GetNodes()[Found.m_Node].m_Octants[Found.m_Octant];

    if (Octant.m_VisiblePairs == ProbeVisibilityHeader::Octant::kAllPairs)
    {
        return kAllCorners;
    }

    int Nearest = -1;
    float LeastInReach = kFar;
    float LeastBeyond = kFar;

    for (int Corner = 0; Corner < kCornerCount; ++Corner)
    {
        if (Found.m_Corners[static_cast<size_t>(Corner)] == kNoProbe)
        {
            continue;
        }

        const float X = (Corner & 1) != 0 ? 1.0f - Found.m_Place[0] : Found.m_Place[0];
        const float Y = (Corner & 2) != 0 ? 1.0f - Found.m_Place[1] : Found.m_Place[1];
        const float Z = (Corner & 4) != 0 ? 1.0f - Found.m_Place[2] : Found.m_Place[2];
        const float Distance = sqrtf(Y * Y + X * X + Z * Z);
        const float Reach = static_cast<float>(Octant.m_Reach[Corner]) * kReachPerStep;

        if (Distance <= Reach)
        {
            if (Distance < LeastInReach)
            {
                LeastInReach = Distance;
                Nearest = Corner;
            }
        }
        else if (LeastInReach == kFar && Distance - Reach < LeastBeyond)
        {
            LeastBeyond = Distance - Reach;
            Nearest = Corner;
        }
    }

    uint32_t Visible = 0;

    for (int Corner = 0; Nearest >= 0 && Corner < kCornerCount; ++Corner)
    {
        const bool bIsVisible = Corner == Nearest || Octant.IsPairVisible(std::min(Corner, Nearest), std::max(Corner, Nearest));
        Visible |= bIsVisible ? 1u << Corner : 0u;
    }

    return Visible;
}

/** @brief Retail weighs several sets against each other; of octrees it takes only one, whose weight then is 1, but for rounding. */
float InterpolationInputSet::GetOwnWeight(Float4 Place) const noexcept
{
    static constexpr float kFalloff = -8.0f;
    static constexpr float kReach = 1.5f;
    static constexpr float kMiddle = 0.5f;

    const float Distance = SquareRoot(LengthSquared3(GetWayToBox(Place))).GetX() + m_HalfSize.Splat<3>().GetX();
    const float Way = Distance / (Distance * kReach) * kReach - kMiddle;
    const float Weight = powf(std::numbers::e_v<float>, Way * Way * kFalloff);

    return 1.0f / Weight * Weight;
}

size_t InterpolationInputSet::FindProbes(Float4 Place, float Weight, int32_t Number, std::array<ProbeInterpolant, 8>& Found) const noexcept
{
    const Part Near = FindPart(Place);
    const uint32_t Visible = FindVisibleCorners(Near);
    size_t Count = 0;
    float Sum = 0.0f;

    for (size_t Corner = 0; Corner < Near.m_Corners.size(); ++Corner)
    {
        const float X = (Corner & 1) != 0 ? Near.m_Place[0] : 1.0f - Near.m_Place[0];
        const float Y = (Corner & 2) != 0 ? Near.m_Place[1] : 1.0f - Near.m_Place[1];
        const float Z = (Corner & 4) != 0 ? Near.m_Place[2] : 1.0f - Near.m_Place[2];
        const float Share = Y * X * Z;

        if (Near.m_Corners[Corner] != kNoProbe && (Visible >> Corner & 1) != 0 && Share > 0.0f)
        {
            Found[Count++] = { Number, static_cast<int32_t>(Near.m_Corners[Corner]), Share };
            Sum += Share;
        }
    }

    for (size_t Index = 0; Index < Count; ++Index)
    {
        Found[Index].m_Weight = Weight * (1.0f / Sum * Found[Index].m_Weight);
    }

    std::stable_sort(Found.begin(), Found.begin() + static_cast<ptrdiff_t>(Count),
                     [](const ProbeInterpolant& Left, const ProbeInterpolant& Right) { return Left.m_Weight < Right.m_Weight; });

    return Count;
}

// ---- a system without a lightmap -----------------------------------------------------------------------------------

/** @brief Where the light of probes on a cluster is taken. m_ClusterProbeSampleBounceData in retail's error text. */
struct ClusterSample
{
    float m_Place[4];
    float m_Normal[4];
};

static std::span<const ClusterSample> GetSamples(const InputWorkspace& System) noexcept
{
    const auto* Header = System.m_ClusterProbeSampleBounceData.Get<ClusterListHeader>();

    if (Header == nullptr)
    {
        return {};
    }

    return { reinterpret_cast<const ClusterSample*>(Header + 1), Header->m_Count };
}

bool ProbeBounceWorkspace::IsPossible(const InputWorkspace& System) noexcept
{
    return System.m_ClusterProbeSampleBounceData.m_Data != nullptr;
}

/** @brief 0x140739270 with 0x140764C10, 0x140764D70 and 0x140766B50 (read). */
void ProbeBounceWorkspace::FindProbes(const InputWorkspace& System, std::span<const InterpolationInputSet> Sets)
{
    const DenormalsAreZero Mode;
    m_Clusters.assign(GetSamples(System).size(), {});

    for (size_t Index = 0; Index < m_Clusters.size(); ++Index)
    {
        const Float4 Place = _mm_loadu_ps(GetSamples(System)[Index].m_Place);
        const InterpolationInputSet* Best = nullptr;
        float BestFitness = 0.0f;

        // Retail takes the one with the lower address when two are alike; here it is the first.
        for (const InterpolationInputSet& Set : Sets)
        {
            const float Fitness = Set.IsUsable() ? Set.GetFitness(Place) : 0.0f;

            if (Set.IsUsable() && (Best == nullptr || Fitness < BestFitness))
            {
                Best = &Set;
                BestFitness = Fitness;
            }
        }

        if (Best != nullptr)
        {
            const auto Number = static_cast<int32_t>(Best - Sets.data());
            m_Clusters[Index].m_Count = Best->FindProbes(Place, Best->GetOwnWeight(Place), Number, m_Clusters[Index].m_Probes);
        }
    }
}

void ProbeBounceWorkspace::Update(const InputWorkspace& System, std::span<const InterpolationInputSet> Sets,
                                  IncidentLightingBuffer& Bounce) const noexcept
{
    const DenormalsAreZero Mode;
    const std::span<const ClusterSample> Samples = GetSamples(System);

    for (size_t Index = 0; Index < m_Clusters.size(); ++Index)
    {
        if (m_Clusters[Index].m_Count == 0)
        {
            continue;
        }

        Float4 Colours[ProbeLight::kColourCount] = { Float4::Zero(), Float4::Zero(), Float4::Zero() };
        Float4 Sum = Float4::Zero();

        for (const ProbeInterpolant& Probe : std::span(m_Clusters[Index].m_Probes).first(m_Clusters[Index].m_Count))
        {
            const ProbeLight& Light = Sets[static_cast<size_t>(Probe.m_ProbeSet)].GetLight(Probe.m_Probe);
            const Float4 Weight = Float4::Splat(Probe.m_Weight);

            for (size_t Colour = 0; Colour < std::size(Colours); ++Colour)
            {
                Colours[Colour] = Colours[Colour] + Float4::Load(Light.m_Coefficients[Colour]) * Weight;
            }

            Sum = Sum + Weight;
        }

        const Float4 Scale = AreAll(IsLess(Float4::Zero(), Sum)) ? Reciprocal(Sum) : Float4::Zero();

        // The light from everywhere, and what more of it comes from the side that the cluster faces.
        const Float4 Normal = Select(MaskXyz(), Normalise(_mm_loadu_ps(Samples[Index].m_Normal)), Float4::Splat(1.0f));
        const Float4 Harmonics = _mm_shuffle_ps(Normal, Normal, _MM_SHUFFLE(2, 1, 0, 3));
        const Float4 Red = SumLanes(Scale * Colours[0] * Harmonics) & LaneMask(true, false, false, false);
        const Float4 Green = SumLanes(Scale * Colours[1] * Harmonics) & LaneMask(false, true, false, false);
        const Float4 Blue = SumLanes(Scale * Colours[2] * Harmonics) & LaneMask(false, false, true, false);
        StoreLightValue(Bounce.GetValues(), Index, Bounce.m_Precision, Max(Red + Green + Blue, Float4::Zero()));
    }
}

} // namespace Enlighten
