#include "enlighten/RadDataBlock.h"

#include <algorithm>
#include <initializer_list>

#include "enlighten/GeoInputStream.h"

namespace Enlighten
{

static constexpr uint64_t kSimdAlignment = Geo::kDataBlockAlignment;
static constexpr uint32_t kMaxRecords = 1u << 24;  // far above anything in the game's files; keeps every product inside 64 bits
static constexpr uint32_t kSimdSamples = 4;        // samples are kept in fours

/** @brief Walks along a block and keeps in mind whether it ever left it. Ours. */
class LayoutWalker
{
public:
    explicit LayoutWalker(std::span<const uint8_t> Block) noexcept : m_Block(Block) {}

    template <typename T>
    const T* Header(void) noexcept
    {
        return Array<T>(1);
    }

    /** @brief Count records of T from here on, or null when the block ends before that. */
    template <typename T>
    const T* Array(uint64_t Count) noexcept
    {
        const uint64_t Start = m_Position;
        m_Position += Count * sizeof(T);
        m_bInside = m_bInside && Count <= kMaxRecords * sizeof(uint64_t) && m_Position <= m_Block.size();

        return m_bInside ? reinterpret_cast<const T*>(m_Block.data() + Start) : nullptr;
    }

    void Align(uint64_t Alignment) noexcept { m_Position = (m_Position + Alignment - 1) / Alignment * Alignment; }

    uint64_t GetPosition(void) const noexcept { return m_Position; }
    bool IsInside(void) const noexcept { return m_bInside; }

    /** @brief Whether nothing is left but what fills the last 16 bytes. */
    bool IsAtEnd(void) const noexcept
    {
        return m_bInside && m_Position <= m_Block.size() && m_Block.size() - m_Position < kSimdAlignment;
    }

private:
    std::span<const uint8_t> m_Block;
    uint64_t m_Position = 0;
    bool m_bInside = true;
};

static bool AreCounts(std::initializer_list<int64_t> Counts) noexcept
{
    return std::ranges::all_of(Counts, [](int64_t Count) { return Count >= 0 && Count <= kMaxRecords; });
}

static constexpr const char* kTooShort = "a data block is too short for its header";
static constexpr const char* kWrongSignature = "a data block has the wrong signature or version";
static constexpr const char* kImpossibleCount = "a data block has an impossible count";
static constexpr const char* kWrongPlace = "a data block's record does not begin where the one before it ends";
static constexpr const char* kWrongEnd = "a data block does not end where its records do";

template <typename T>
static const T* AlignPointer(const void* Address, size_t Alignment) noexcept
{
    return reinterpret_cast<const T*>((reinterpret_cast<uintptr_t>(Address) + Alignment - 1) / Alignment * Alignment);
}

/**
 * @brief Whether the clusters of a group are ones that their systems have. Those of the last system in the list of a lightmap, which is
 * none, have no number and are never looked at.
 * @param Sizes how many values each system has, less one.
 */
static bool AreClustersInside(std::span<const Geo::GeoGuid> Systems, std::span<const int32_t> Sizes, const uint16_t* ClustersOfSystem,
                              std::span<const uint32_t> Clusters) noexcept
{
    size_t First = 0;

    for (size_t System = 0; System < Systems.size(); ++System)
    {
        const size_t Count = ClustersOfSystem[System];

        if (First + Count > Clusters.size())
        {
            return false;
        }

        const auto IsOutside = [Size = Sizes[System]](uint32_t Cluster) { return static_cast<int64_t>(Cluster) > Size; };

        if (Systems[System] != Geo::kInvalidGuid && std::ranges::any_of(Clusters.subspan(First, Count), IsOutside))
        {
            return false;
        }

        First += Count;
    }

    return First == Clusters.size();
}

static constexpr const char* kWrongClusters = "a group has clusters that its systems do not have";

RadiosityHeader::GroupLists RadiosityHeader::PixelGroup::GetLists(void) const noexcept
{
    const size_t Clusters = m_ClusterCount;
    GroupLists Lists{};
    Lists.m_ClusterScales = reinterpret_cast<const uint16_t*>(reinterpret_cast<const uint8_t*>(this) + m_DataOffset);
    Lists.m_Clusters = AlignPointer<uint32_t>(Lists.m_ClusterScales + Clusters, sizeof(uint32_t));
    Lists.m_ClustersOfSystem = reinterpret_cast<const uint16_t*>(Lists.m_Clusters + Clusters);
    Lists.m_Directions = AlignPointer<uint8_t>(Lists.m_ClustersOfSystem + 2 * size_t{ m_SystemCount }, kSimdAlignment);
    Lists.m_Weights = Lists.m_Directions + Clusters * m_QuadCount;
    Lists.m_PixelX = AlignPointer<uint16_t>(Lists.m_Weights + (Clusters * m_PixelCount >> m_WeightShift), sizeof(uint32_t));
    Lists.m_PixelY = Lists.m_PixelX + m_PixelCount;
    Lists.m_Normals = reinterpret_cast<const uint8_t(*)[4]>(Lists.m_PixelY + m_PixelCount);

    return Lists;
}

std::span<const uint8_t> RadiosityHeader::GetNeighbours(void) const noexcept
{
    const auto Sizes = GetInputSizes();

    return { AlignPointer<uint8_t>(Sizes.data() + Sizes.size(), kSimdAlignment), size_t{ GetQuadsPerRow() } * GetQuadRows() };
}

static const char* FindRadiosityFault(std::span<const uint8_t> Block) noexcept
{
    LayoutWalker Walker(Block);
    const auto* Header = Walker.Header<RadiosityHeader>();

    if (Header == nullptr)
    {
        return kTooShort;
    }

    if (Header->m_Signature != kRadiositySignature || Header->m_Version != kRadiosityVersion)
    {
        return kWrongSignature;
    }

    if (!AreCounts({ Header->m_GroupCount, Header->m_SystemCount }) || Header->m_Width % 2 != 0 || Header->m_Height % 2 != 0)
    {
        return kImpossibleCount;
    }

    const auto* Groups = Walker.Array<RadiosityHeader::PixelGroup>(static_cast<uint64_t>(Header->m_GroupCount));
    Walker.Array<Geo::GeoGuid>(static_cast<uint64_t>(Header->m_SystemCount));
    Walker.Array<int32_t>(static_cast<uint64_t>(Header->m_SystemCount));
    Walker.Align(kSimdAlignment);
    Walker.Array<uint8_t>(uint64_t{ Header->m_Width } * Header->m_Height / 4); // a byte for each square of 2 by 2
    Walker.Align(kSimdAlignment);

    if (!Walker.IsInside())
    {
        return kTooShort;
    }

    uint64_t Pixels = 0;
    uint64_t Quads = 0;

    for (int32_t Index = 0; Index < Header->m_GroupCount; ++Index)
    {
        const RadiosityHeader::PixelGroup& Group = Groups[Index];
        const uint64_t GroupStart = sizeof(RadiosityHeader) + sizeof(RadiosityHeader::PixelGroup) * static_cast<uint64_t>(Index);

        if (Group.m_DataOffset < 0 || GroupStart + static_cast<uint64_t>(Group.m_DataOffset) != Walker.GetPosition())
        {
            return kWrongPlace;
        }

        if (Group.m_SystemCount != Header->m_SystemCount || Group.m_WeightShift != 1 || Group.m_ClusterCount % 2 != 0 ||
            Group.m_CopiedPixelCount != 0 || Group.m_CopiedQuadCount != 0)
        {
            return kImpossibleCount;
        }

        Walker.Array<uint16_t>(Group.m_ClusterCount);
        Walker.Align(sizeof(uint32_t));
        const auto* Clusters = Walker.Array<uint32_t>(Group.m_ClusterCount);
        const auto* ClustersOfSystem = Walker.Array<uint16_t>(Group.m_SystemCount);
        Walker.Array<uint16_t>(Group.m_SystemCount);
        Walker.Align(kSimdAlignment);
        Walker.Array<uint8_t>(uint64_t{ Group.m_ClusterCount } * Group.m_QuadCount);
        Walker.Array<uint8_t>((uint64_t{ Group.m_ClusterCount } * Group.m_PixelCount) >> Group.m_WeightShift);
        Walker.Align(sizeof(uint32_t));
        const auto* PixelX = Walker.Array<uint16_t>(Group.m_PixelCount);
        const auto* PixelY = Walker.Array<uint16_t>(Group.m_PixelCount);
        Walker.Array<uint32_t>(Group.m_QuadCount);
        Walker.Align(kSimdAlignment);

        if (!Walker.IsInside())
        {
            return kTooShort;
        }

        if (!AreClustersInside(Header->GetSystems(), Header->GetInputSizes(), ClustersOfSystem, { Clusters, Group.m_ClusterCount }))
        {
            return kWrongClusters;
        }

        for (uint32_t Pixel = 0; Pixel < Group.m_PixelCount; ++Pixel)
        {
            if (PixelX[Pixel] >= Header->m_Width || PixelY[Pixel] >= Header->m_Height)
            {
                return "a pixel lies outside the lightmap";
            }
        }

        Pixels += Group.m_PixelCount;
        Quads += Group.m_QuadCount;
    }

    Walker.Array<uint8_t>(kSimdAlignment); // zeros, so that reading 16 bytes at a time never leaves the block

    if (Pixels != Header->m_PixelCount || Quads != Header->m_QuadCount)
    {
        return kImpossibleCount;
    }

    return Walker.IsAtEnd() ? nullptr : kWrongEnd;
}

static const char* FindInputWorkspaceFault(std::span<const uint8_t> Block) noexcept
{
    LayoutWalker Walker(Block);
    const auto* Header = Walker.Header<InputWorkspaceHeader>();

    if (Header == nullptr)
    {
        return kTooShort;
    }

    if (Header->m_Signature != kInputWorkspaceSignature)
    {
        return kWrongSignature;
    }

    if (!AreCounts({ Header->m_SampleCount, Header->m_ClusterCount, Header->m_NodeCount }) || Header->m_NodeCount < Header->m_ClusterCount)
    {
        return kImpossibleCount;
    }

    const auto IsHere = [&Walker](int32_t Offset) { return Offset >= 0 && static_cast<uint64_t>(Offset) == Walker.GetPosition(); };
    const uint64_t Clusters = static_cast<uint64_t>(Header->m_ClusterCount);
    bool bInPlace = true;

    Walker.Align(kSimdAlignment);
    bInPlace = bInPlace && IsHere(Header->m_SampleOffset);
    Walker.Array<uint32_t>(static_cast<uint64_t>(Header->m_SampleCount));

    Walker.Align(kSimdAlignment);
    bInPlace = bInPlace && IsHere(Header->m_ClusterOffset);
    Walker.Array<InputWorkspaceHeader::Bounds>(Clusters);
    bInPlace = bInPlace && IsHere(Header->m_BlockOffset);
    static constexpr uint64_t kPerBlock = InputWorkspaceHeader::kClustersPerBlock;
    Walker.Array<InputWorkspaceHeader::Bounds>((Clusters + kPerBlock - 1) / kPerBlock);

    Walker.Align(kSimdAlignment);
    bInPlace = bInPlace && IsHere(Header->m_ClusterStartsOffset);
    const auto* Starts = Walker.Array<int32_t>(Clusters + 1);

    Walker.Align(kSimdAlignment);
    bInPlace = bInPlace && IsHere(Header->m_TreeOffset);
    const auto* Tree = Walker.Header<ClusterTreeHeader>();
    const auto* ClusterSizes = Walker.Array<uint8_t>(2 * static_cast<uint64_t>(Header->m_NodeCount));

    if (!Walker.IsInside())
    {
        return kTooShort;
    }

    if (!bInPlace)
    {
        return kWrongPlace;
    }

    if (Tree->m_Signature != kClusterTreeSignature || Tree->m_Version != kClusterTreeVersion)
    {
        return kWrongSignature;
    }

    if (Tree->m_ClusterCount != Header->m_ClusterCount || Tree->m_InnerNodeCount != Header->m_NodeCount - Header->m_ClusterCount ||
        Starts[0] != 0 || int64_t{ Starts[Clusters] } * kSimdSamples != Header->m_SampleCount)
    {
        return kImpossibleCount;
    }

    for (uint64_t Cluster = 0; Cluster < Clusters; ++Cluster)
    {
        if (Starts[Cluster + 1] - Starts[Cluster] != ClusterSizes[Cluster])
        {
            return "a cluster's size differs from the distance to the next one";
        }
    }

    return Walker.IsAtEnd() ? nullptr : kWrongEnd;
}

static const char* FindProbeSetFault(std::span<const uint8_t> Block) noexcept
{
    LayoutWalker Walker(Block);
    const auto* Header = Walker.Header<ProbeSetHeader>();

    if (Header == nullptr)
    {
        return kTooShort;
    }

    if (Header->m_Signature != kProbeSetSignature || Header->m_Version != kProbeSetVersion)
    {
        return kWrongSignature;
    }

    if (!AreCounts({ Header->m_ProbeCount }))
    {
        return kImpossibleCount;
    }

    const auto* Probes = Walker.Array<ProbeSetHeader::Probe>(static_cast<uint64_t>(Header->m_ProbeCount));
    Walker.Array<Geo::GeoGuid>(Header->m_SystemCount);
    Walker.Array<int32_t>(Header->m_SystemCount);
    Walker.Align(sizeof(uint64_t));
    Walker.Array<uint64_t>(uint64_t{ Header->m_SystemCount } + Header->m_SystemCount % 2); // zeros: room for an address each (inferred)
    Walker.Align(kSimdAlignment);

    if (!Walker.IsInside())
    {
        return kTooShort;
    }

    for (int32_t Index = 0; Index < Header->m_ProbeCount; ++Index)
    {
        const ProbeSetHeader::Probe& Probe = Probes[Index];
        const uint64_t ProbeStart = sizeof(ProbeSetHeader) + sizeof(ProbeSetHeader::Probe) * static_cast<uint64_t>(Index);

        if (ProbeStart + Probe.m_DataOffset != Walker.GetPosition())
        {
            return kWrongPlace;
        }

        Walker.Array<uint8_t>(uint64_t{ Probe.m_ClusterCount } * Probe.m_CoefficientCount);
        Walker.Align(kSimdAlignment);
        Walker.Array<uint16_t>(Probe.m_CoefficientCount);
        Walker.Align(sizeof(uint32_t));
        Walker.Array<uint32_t>(Probe.m_ClusterCount); // which cluster
        Walker.Array<uint16_t>(Probe.m_SystemCount);
        Walker.Align(kSimdAlignment);
    }

    return Walker.IsAtEnd() ? nullptr : kWrongEnd;
}

/** @brief Free bytes in front of the weights of a group of probes. */
static constexpr size_t kGapBeforeWeights = 14;

EntireProbeSetHeader::GroupLists EntireProbeSetHeader::ProbeGroup::GetLists(void) const noexcept
{
    const size_t Clusters = m_ClusterCount;
    GroupLists Lists{};
    Lists.m_ClusterScales = reinterpret_cast<const uint16_t*>(reinterpret_cast<const uint8_t*>(this) + m_DataOffset);
    Lists.m_Clusters = AlignPointer<uint32_t>(Lists.m_ClusterScales + Clusters, sizeof(uint32_t));
    Lists.m_ClustersOfSystem = reinterpret_cast<const uint16_t*>(Lists.m_Clusters + Clusters);
    Lists.m_Weights = reinterpret_cast<const uint8_t*>(Lists.m_ClustersOfSystem + 2 * size_t{ m_SystemCount }) + kGapBeforeWeights;
    Lists.m_Directions = Lists.m_Weights + (Clusters + 1) / 2 * m_ProbeCount;
    Lists.m_Probes = AlignPointer<int32_t>(Lists.m_Directions + Clusters * m_ProbeCount, sizeof(uint32_t));

    return Lists;
}

static const char* FindEntireProbeSetFault(std::span<const uint8_t> Block) noexcept
{
    LayoutWalker Walker(Block);
    const auto* Header = Walker.Header<EntireProbeSetHeader>();

    if (Header == nullptr)
    {
        return kTooShort;
    }

    if (Header->m_Signature != kProbeSetSignature || Header->m_Version != kProbeSetVersion)
    {
        return kWrongSignature;
    }

    if (!AreCounts({ Header->m_GroupCount, Header->m_SystemCount }))
    {
        return kImpossibleCount;
    }

    const auto* Groups = Walker.Array<EntireProbeSetHeader::ProbeGroup>(static_cast<uint64_t>(Header->m_GroupCount));
    Walker.Array<Geo::GeoGuid>(static_cast<uint64_t>(Header->m_SystemCount));
    Walker.Array<int32_t>(static_cast<uint64_t>(Header->m_SystemCount));
    Walker.Align(kSimdAlignment);

    if (!Walker.IsInside())
    {
        return kTooShort;
    }

    for (int32_t Index = 0; Index < Header->m_GroupCount; ++Index)
    {
        const EntireProbeSetHeader::ProbeGroup& Group = Groups[Index];
        const uint64_t GroupStart = sizeof(EntireProbeSetHeader) + sizeof(EntireProbeSetHeader::ProbeGroup) * static_cast<uint64_t>(Index);

        if (Group.m_DataOffset < 0 || GroupStart + static_cast<uint64_t>(Group.m_DataOffset) != Walker.GetPosition())
        {
            return kWrongPlace;
        }

        if (Group.m_SystemCount != Header->m_SystemCount)
        {
            return kImpossibleCount;
        }

        Walker.Array<uint16_t>(Group.m_ClusterCount);
        Walker.Align(sizeof(uint32_t));
        const auto* Clusters = Walker.Array<uint32_t>(Group.m_ClusterCount);
        const auto* ClustersOfSystem = Walker.Array<uint16_t>(Group.m_SystemCount);
        Walker.Array<uint16_t>(Group.m_SystemCount);
        Walker.Array<uint8_t>(kGapBeforeWeights);
        Walker.Array<uint8_t>(uint64_t{ Group.m_ProbeCount } * ((Group.m_ClusterCount + 1u) / 2)); // weights
        Walker.Array<uint8_t>(uint64_t{ Group.m_ProbeCount } * Group.m_ClusterCount);              // directions
        Walker.Align(sizeof(uint32_t));
        Walker.Array<int32_t>(Group.m_ProbeCount); // which probe
        Walker.Align(kSimdAlignment);

        if (!Walker.IsInside())
        {
            return kTooShort;
        }

        if (!AreClustersInside(Header->GetSystems(), Header->GetInputSizes(), ClustersOfSystem, { Clusters, Group.m_ClusterCount }))
        {
            return kWrongClusters;
        }
    }

    Walker.Array<uint8_t>(kSimdAlignment); // zeros, as behind the groups of pixels

    return Walker.IsAtEnd() ? nullptr : kWrongEnd;
}

static const char* FindClusterMaterialsFault(std::span<const uint8_t> Block) noexcept
{
    LayoutWalker Walker(Block);
    const auto* Header = Walker.Header<ClusterMaterialsHeader>();

    if (Header == nullptr)
    {
        return kTooShort;
    }

    if (Header->m_Size != Block.size() || !AreCounts({ Header->m_KeyCount, Header->m_ClusterCount, Header->m_SampleCount }))
    {
        return kImpossibleCount;
    }

    Walker.Align(kSimdAlignment);
    bool bInPlace = Header->m_KeyOffset == Walker.GetPosition();
    Walker.Array<uint64_t>(Header->m_KeyCount);

    Walker.Align(kSimdAlignment);
    bInPlace = bInPlace && Header->m_CountOffset == Walker.GetPosition();
    const auto* Counts = Walker.Array<uint16_t>(Header->m_ClusterCount);

    if (Counts == nullptr)
    {
        return kTooShort;
    }

    uint64_t Pairs = 0;

    for (uint32_t Cluster = 0; Cluster < Header->m_ClusterCount; ++Cluster)
    {
        Pairs += Counts[Cluster];
    }

    Walker.Align(kSimdAlignment);
    bInPlace = bInPlace && Header->m_PartOffset == Walker.GetPosition();
    Walker.Array<ClusterMaterialsHeader::Part>(Pairs);
    bInPlace = bInPlace && Header->m_TexelOffset == Walker.GetPosition();
    Walker.Array<ClusterMaterialsHeader::Texel>(Header->m_SampleCount);
    bInPlace = bInPlace && Header->m_WeightOffset == Walker.GetPosition();
    Walker.Array<uint8_t[2]>(Header->m_SampleCount);

    if (!bInPlace)
    {
        return kWrongPlace;
    }

    return Walker.IsAtEnd() ? nullptr : kWrongEnd;
}

static const char* FindMaterialGuidsFault(std::span<const uint8_t> Block) noexcept
{
    LayoutWalker Walker(Block);
    const auto* Header = Walker.Header<MaterialGuidsHeader>();

    if (Header == nullptr)
    {
        return kTooShort;
    }

    if (Header->m_Size != Block.size() ||
        !AreCounts({ Header->m_InstanceCount, Header->m_RangeCount, Header->m_GeometryCount, Header->m_MaterialCount }))
    {
        return kImpossibleCount;
    }

    Walker.Align(sizeof(uint64_t));
    bool bInPlace = Header->m_InstanceOffset == Walker.GetPosition();
    Walker.Array<MaterialGuidsHeader::Instance>(Header->m_InstanceCount);
    bInPlace = bInPlace && Header->m_RangeOffset == Walker.GetPosition();
    Walker.Array<MaterialGuidsHeader::Range>(Header->m_RangeCount);
    bInPlace = bInPlace && Header->m_GeometryOffset == Walker.GetPosition();
    Walker.Array<uint32_t[8]>(Header->m_GeometryCount);
    bInPlace = bInPlace && Header->m_MaterialOffset == Walker.GetPosition();
    Walker.Array<uint32_t[6]>(Header->m_MaterialCount);

    if (!bInPlace)
    {
        return kWrongPlace;
    }

    return Walker.IsAtEnd() ? nullptr : kWrongEnd;
}

/** @brief What follows the numbers for the sky, which fill up whole groups of four. */
static const uint8_t* GetBehindSky(const ProbeOctreeHeader& Header) noexcept
{
    const size_t Values = (static_cast<size_t>(Header.m_ProbeCount) + static_cast<size_t>(Header.m_VirtualProbeCount)) *
                          Header.m_EnvironmentValues;

    return reinterpret_cast<const uint8_t*>(&Header + 1) + (Values + kSimdSamples - 1) / kSimdSamples * kSimdSamples * sizeof(float);
}

std::span<const ProbeOctreeHeader::Node> ProbeOctreeHeader::GetNodes(void) const noexcept
{
    return { reinterpret_cast<const Node*>(GetBehindSky(*this)), static_cast<size_t>(m_NodeCount) };
}

const uint32_t* ProbeOctreeHeader::GetRootProbes(void) const noexcept
{
    return m_NodeCount == 0 ? reinterpret_cast<const uint32_t*>(GetBehindSky(*this)) : nullptr;
}

std::span<const ProbeOctreeHeader::VirtualProbe> ProbeOctreeHeader::GetVirtualProbes(void) const noexcept
{
    const std::span<const Node> Nodes = GetNodes();

    return { reinterpret_cast<const VirtualProbe*>(Nodes.data() + Nodes.size()), static_cast<size_t>(m_VirtualProbeCount) };
}

static const char* FindOctreeFault(std::span<const uint8_t> Block) noexcept
{
    LayoutWalker Walker(Block);
    const auto* Header = Walker.Header<ProbeOctreeHeader>();

    if (Header == nullptr)
    {
        return kTooShort;
    }

    if (Header->m_Signature != kProbeOctreeSignature || Header->m_Version != kProbeSetVersion)
    {
        return kWrongSignature;
    }

    if (!AreCounts({ Header->m_ProbeCount, Header->m_VirtualProbeCount }) || Header->m_ProbesOfLevel[0] != Header->m_ProbeCount ||
        Header->m_VirtualProbesOfLevel[0] != Header->m_VirtualProbeCount)
    {
        return kImpossibleCount;
    }

    const uint64_t Probes = static_cast<uint64_t>(Header->m_ProbeCount) + static_cast<uint64_t>(Header->m_VirtualProbeCount);
    const uint64_t Values = Probes * Header->m_EnvironmentValues;
    Walker.Array<float>((Values + kSimdSamples - 1) / kSimdSamples * kSimdSamples);

    if (Header->m_NodeCount == 0)
    {
        Walker.Array<uint32_t>(ProbeOctreeHeader::kProbesPerNode);
    }
    else
    {
        Walker.Array<ProbeOctreeHeader::Node>(Header->m_NodeCount);
        Walker.Array<ProbeOctreeHeader::VirtualProbe>(static_cast<uint64_t>(Header->m_VirtualProbeCount));
    }

    return Walker.IsInside() && Walker.GetPosition() == Block.size() ? nullptr : kWrongEnd;
}

/** @brief A block that is a small header and Count records of RecordSize. */
static const char* FindListFault(std::span<const uint8_t> Block, uint32_t Signature, uint64_t RecordSize) noexcept
{
    LayoutWalker Walker(Block);
    const auto* Header = Walker.Header<ProbeListHeader>();

    if (Header == nullptr)
    {
        return kTooShort;
    }

    if (Header->m_Signature != Signature || Header->m_Version != kProbeSetVersion)
    {
        return kWrongSignature;
    }

    if (!AreCounts({ Header->m_Count }))
    {
        return kImpossibleCount;
    }

    Walker.Array<uint8_t>(static_cast<uint64_t>(Header->m_Count) * RecordSize);

    return Walker.IsAtEnd() ? nullptr : kWrongEnd;
}

static const char* FindClusterListFault(std::span<const uint8_t> Block, uint64_t RecordSize) noexcept
{
    LayoutWalker Walker(Block);
    const auto* Header = Walker.Header<ClusterListHeader>();

    if (Header == nullptr || !AreCounts({ Header->m_Count }))
    {
        return kTooShort;
    }

    Walker.Array<uint8_t>(Header->m_Count * RecordSize);

    return Walker.IsInside() && Walker.GetPosition() == Block.size() ? nullptr : kWrongEnd;
}

std::span<const ResamplingHeader::SinglePixel> ResamplingHeader::GetSinglePixels(void) const noexcept
{
    const size_t Clusters = static_cast<size_t>(m_ClusterCount);
    const auto* Counts = reinterpret_cast<const uint16_t*>(this + 1);
    const auto* Weighted = AlignPointer<WeightedPixel>(Counts + Clusters, kSimdAlignment);

    return { AlignPointer<SinglePixel>(Weighted + m_WeightedPixelCount, kSimdAlignment), Clusters };
}

std::span<const uint32_t> ResamplingHeader::GetStarts(void) const noexcept
{
    const auto Pixels = GetSinglePixels();

    return { AlignPointer<uint32_t>(Pixels.data() + Pixels.size(), kSimdAlignment), static_cast<size_t>(m_StartCount) };
}

static const char* FindResamplingFault(std::span<const uint8_t> Block) noexcept
{
    LayoutWalker Walker(Block);
    const auto* Header = Walker.Header<ResamplingHeader>();

    if (Header == nullptr)
    {
        return kTooShort;
    }

    if (Header->m_Signature != kResamplingSignature || Header->m_Version != kResamplingVersion)
    {
        return kWrongSignature;
    }

    if (!AreCounts({ Header->m_ClusterCount, Header->m_StartCount - 1, Header->m_WeightedPixelCount }))
    {
        return kImpossibleCount;
    }

    const uint64_t Clusters = static_cast<uint64_t>(Header->m_ClusterCount);
    const auto* Counts = Walker.Array<uint16_t>(Clusters);
    Walker.Align(kSimdAlignment);
    Walker.Array<ResamplingHeader::WeightedPixel>(static_cast<uint64_t>(Header->m_WeightedPixelCount));
    Walker.Align(kSimdAlignment);
    const auto* Pixels = Walker.Array<ResamplingHeader::SinglePixel>(Clusters);
    Walker.Align(kSimdAlignment);
    const auto* Starts = Walker.Array<uint32_t>(static_cast<uint64_t>(Header->m_StartCount));

    if (Counts == nullptr || Pixels == nullptr || Starts == nullptr)
    {
        return kTooShort;
    }

    uint64_t Entries = 0;

    for (uint64_t Cluster = 0; Cluster < Clusters; ++Cluster)
    {
        Entries += Counts[Cluster];
    }

    if (Entries != static_cast<uint64_t>(Header->m_WeightedPixelCount) || Starts[0] != 0 || Starts[Header->m_StartCount - 1] != Clusters ||
        !std::is_sorted(Starts, Starts + Header->m_StartCount))
    {
        return kImpossibleCount;
    }

    if (std::any_of(Pixels, Pixels + Clusters, [Clusters](const auto& Pixel) { return Pixel.m_Cluster >= Clusters; }))
    {
        return "light goes back onto a cluster that is not there";
    }

    return Walker.IsAtEnd() ? nullptr : kWrongEnd;
}

const char* FindFault(RadDataType Type, std::span<const uint8_t> Block) noexcept
{
    static constexpr uint64_t kVisibilityBytesPerNode = 96;
    static constexpr uint64_t kUnknown22Size = 16;
    static constexpr uint64_t kUnknown23Size = 32;

    switch (Type)
    {
    case RadDataType::Radiosity:
        return FindRadiosityFault(Block);
    case RadDataType::InputWorkspace:
        return FindInputWorkspaceFault(Block);
    case RadDataType::ProbeSet:
        return FindProbeSetFault(Block);
    case RadDataType::ClusterMaterials:
        return FindClusterMaterialsFault(Block);
    case RadDataType::MaterialGuids:
        return FindMaterialGuidsFault(Block);
    case RadDataType::OctreeInterpolation:
        return FindOctreeFault(Block);
    case RadDataType::ProbeVisibility:
        return FindListFault(Block, kProbeVisibilitySignature, kVisibilityBytesPerNode);
    case RadDataType::InputUnknown22:
        return FindClusterListFault(Block, kUnknown22Size);
    case RadDataType::InputUnknown23:
        return FindClusterListFault(Block, kUnknown23Size);
    case RadDataType::EntireProbeSet:
        return FindEntireProbeSetFault(Block);
    case RadDataType::ProbeSetDebug:
        return FindListFault(Block, kProbeDebugSignature, sizeof(float));
    case RadDataType::Resampling:
        return FindResamplingFault(Block);
    default:
        return "a data block is of a kind that the game's files do not have";
    }
}

const char* FindVisibilityFault(std::span<const uint8_t> Block) noexcept
{
    LayoutWalker Walker(Block);
    const auto* Header = Walker.Header<VisibilityHeader>();

    if (Header == nullptr)
    {
        return kTooShort;
    }

    if (Header->m_Signature != kVisibilitySignature || Header->m_Version != kVisibilityVersion)
    {
        return kWrongSignature;
    }

    return Geo::AlignToDataBlock(Header->GetSize()) == Block.size() ? nullptr : kWrongEnd;
}

std::span<const uint8_t> VisibilityHeader::GetBlock(int32_t Index) const noexcept
{
    const auto* Bytes = reinterpret_cast<const uint8_t*>(this);
    const auto* Starts = reinterpret_cast<const uint32_t*>(Bytes + m_BlockTableOffset);
    const uint32_t End = Index + 1 < m_BlockCount ? Starts[Index + 1] : m_BlockSize;

    return { Bytes + m_BlockOffset + Starts[Index], End - Starts[Index] };
}

size_t UnpackVisibilityBlock(std::span<const uint8_t> Packed, std::span<uint8_t> Target) noexcept
{
    static constexpr uint8_t kRepeats = 128;
    size_t Written = 0;

    const auto Write = [&Written, Target](uint8_t Byte)
    {
        if (Written < Target.size())
        {
            Target[Written] = Byte;
        }

        ++Written;
    };

    for (size_t Position = 0; Position < Packed.size();)
    {
        const uint8_t Code = Packed[Position++];

        if (Code < kRepeats)
        {
            const auto Raw = Packed.subspan(Position, std::min<size_t>(Code, Packed.size() - Position));
            std::for_each(Raw.begin(), Raw.end(), Write);
            Position += Code;
        }
        else if (Position < Packed.size())
        {
            const uint8_t Byte = Packed[Position++];

            for (int Left = Code - kRepeats; Left > 0; --Left)
            {
                Write(Byte);
            }
        }
    }

    return Written;
}

const char* FindVisibilityFault(const VisibilityHeader& Visibility, int32_t ClusterCount) noexcept
{
    static constexpr const char* kFault = "the visibility data of a system do not fit together";

    if (Visibility.m_ClustersPerByte != 4 || Visibility.m_PlacesPerBlock != 4 || Visibility.m_BlockCount < 1 ||
        Visibility.m_PlaceCount != Visibility.m_PlacesPerBlock * Visibility.m_BlockCount || Visibility.m_RingCount < 1 ||
        Visibility.m_RingCount > static_cast<int32_t>(VisibilityHeader::kMaxRings) ||
        Visibility.m_BlockTableOffset != static_cast<int32_t>(sizeof(VisibilityHeader)) ||
        Visibility.m_BlockOffset != sizeof(VisibilityHeader) + sizeof(uint32_t) * static_cast<size_t>(Visibility.m_BlockCount))
    {
        return kFault;
    }

    int32_t Places = 0;

    for (int32_t Ring = 0; Ring < Visibility.m_RingCount; ++Ring)
    {
        if (Visibility.m_FirstOfRing[Ring] != Places || Visibility.m_CountOfRing[Ring] == 0)
        {
            return kFault;
        }

        Places += Visibility.m_CountOfRing[Ring];
    }

    if (Places != Visibility.m_UsedPlaceCount || Places > Visibility.m_PlaceCount)
    {
        return kFault;
    }

    const auto* Starts = reinterpret_cast<const uint32_t*>(&Visibility + 1);

    if (Starts[0] != 0 || !std::is_sorted(Starts, Starts + Visibility.m_BlockCount) ||
        Starts[Visibility.m_BlockCount - 1] > Visibility.m_BlockSize)
    {
        return kFault;
    }

    const size_t PlaceSize = Visibility.GetPlaceSize(ClusterCount);

    for (int32_t Block = 0; Block < Visibility.m_BlockCount; ++Block)
    {
        // The last block ends with the last place in use.
        const int32_t PlacesLeft = Visibility.m_UsedPlaceCount - Block * Visibility.m_PlacesPerBlock;
        const int32_t PlacesHeld = std::min(PlacesLeft, Visibility.m_PlacesPerBlock);

        if (PlacesHeld <= 0 || UnpackVisibilityBlock(Visibility.GetBlock(Block), {}) != PlaceSize * static_cast<size_t>(PlacesHeld))
        {
            return "a block of visibility data does not unpack to its size";
        }
    }

    return nullptr;
}

} // namespace Enlighten
