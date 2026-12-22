/**
 * @brief Checks of the lighting library that need no game files. Ours. The files read here are made up in the test, from the layouts in
 * docs/formats/global_illumination.md; what the solver gives is held against the same sums in double precision. A failed check prints its
 * line; the exit code is the number of failures.
 */
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <numbers>
#include <numeric>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "enlighten/BounceResampling.h"
#include "enlighten/CpuWorker.h"
#include "enlighten/DirectInputLighting.h"
#include "enlighten/DirectionalVisibility.h"
#include "enlighten/EnvironmentLighting.h"
#include "enlighten/GeoGuid.h"
#include "enlighten/GeoHash.h"
#include "enlighten/GeoInputStream.h"
#include "enlighten/IndirectInputLighting.h"
#include "enlighten/IrradianceSolver.h"
#include "enlighten/LightList.h"
#include "enlighten/MaterialBuffers.h"
#include "enlighten/PppiManager.h"
#include "enlighten/ProbeBounce.h"
#include "enlighten/ProbeSolver.h"
#include "enlighten/RadDataBlock.h"
#include "enlighten/RadProbeSetCore.h"
#include "enlighten/SystemDataBlock.h"
#include "libtp/gi/AlbedoMap.h"
#include "libtp/gi/LightmapUvMap.h"

static int32_t s_Failures = 0;

#define CHECK(Condition) Check((Condition), #Condition, __LINE__)

static void Check(bool Passed, const char* Condition, int32_t Line)
{
    if (!Passed)
    {
        printf("line %d: %s\n", Line, Condition);
        ++s_Failures;
    }
}

/** @brief Puts a file together. */
class Writer
{
public:
    template <typename T>
    size_t Add(const T& Value)
    {
        const size_t Start = m_Bytes.size();
        const auto* First = reinterpret_cast<const uint8_t*>(&Value);
        m_Bytes.insert(m_Bytes.end(), First, First + sizeof(T));

        return Start;
    }

    template <typename T>
    void Fill(size_t Count, T Value)
    {
        for (size_t Index = 0; Index < Count; ++Index)
        {
            Add(Value);
        }
    }

    void Append(const Writer& Other) { m_Bytes.insert(m_Bytes.end(), Other.m_Bytes.begin(), Other.m_Bytes.end()); }
    void Align(size_t Alignment) { m_Bytes.resize((m_Bytes.size() + Alignment - 1) / Alignment * Alignment); }

    template <typename T>
    void Set(size_t Position, const T& Value)
    {
        memcpy(m_Bytes.data() + Position, &Value, sizeof(T));
    }

    size_t size(void) const { return m_Bytes.size(); }
    std::span<const uint8_t> GetSpan(void) const { return m_Bytes; }
    std::vector<uint8_t>& GetBytes(void) { return m_Bytes; }

private:
    std::vector<uint8_t> m_Bytes;
};

static constexpr Geo::GeoGuid kSystemId = { 0x1234567800000003, 0 };
static constexpr size_t kBlockAlignment = Geo::kDataBlockAlignment;
static constexpr uint64_t kStaleAddress = 0xDDDDDDDDDDDDDDDD; // what a file has where loading puts an address

static Enlighten::RadDataBlock MakeBlock(Enlighten::RadDataType Type, size_t Length)
{
    return { reinterpret_cast<void*>(kStaleAddress), static_cast<int32_t>(Length), Type, 1 };
}

// ---- the blocks of a small system: a lightmap of 4 by 2, one group, two clusters ------------------------------------

// A lightmap of 4 by 2 pixels: the sky, a system, and the entry that every list ends with.
static constexpr uint16_t kLightmapWidth = 4;
static constexpr uint16_t kLightmapHeight = 2;
static constexpr uint16_t kLightmapClusters = 4; // one of the sky, two of the system, one to make the number even
static constexpr uint16_t kClusterScale = 60000;
static constexpr uint8_t kClusterDirection = 7;
static constexpr uint8_t kPackedRoots = 0x3F; // 15 for the first and third cluster, 3 for the second and fourth
static constexpr int32_t kSkyInputs = 2047;
static constexpr int32_t kSystemInputs = 3;

static Writer MakeRadiosity(void)
{
    static constexpr uint16_t kPixels = kLightmapWidth * kLightmapHeight;
    static constexpr uint16_t kQuads = kPixels / 4;
    static constexpr uint16_t kSystems = 3;
    static constexpr uint16_t kFirstPixels[kPixels][2] = { { 0, 0 }, { 2, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 }, { 3, 0 }, { 2, 1 }, { 3, 1 } };

    Writer Out;
    Out.Add(Enlighten::RadiosityHeader{ Enlighten::kRadiositySignature, Enlighten::kRadiosityVersion, 1, kSystems, kLightmapWidth,
                                        kLightmapHeight, kPixels, kQuads, kPixels, kQuads });
    const size_t GroupStart =
        Out.Add(Enlighten::RadiosityHeader::PixelGroup{ kPixels, kQuads, 0, 0, kLightmapClusters, 1, 0, kSystems, 0, 0, {} });
    Out.Add(Geo::kEnvironmentGuid);
    Out.Add(kSystemId);
    Out.Add(Geo::kInvalidGuid);
    Out.Add(kSkyInputs);
    Out.Add(kSystemInputs);
    Out.Add(int32_t{ 0 });
    Out.Align(kBlockAlignment);
    Out.Add(uint8_t{ Enlighten::DirectionNeighbour_Right });
    Out.Add(uint8_t{ Enlighten::DirectionNeighbour_Left });
    Out.Align(kBlockAlignment);
    Out.Set(GroupStart + offsetof(Enlighten::RadiosityHeader::PixelGroup, m_DataOffset), static_cast<int32_t>(Out.size() - GroupStart));

    Out.Fill<uint16_t>(kLightmapClusters - 1, kClusterScale);
    Out.Add(uint16_t{ 0 });
    Out.Align(sizeof(uint32_t));
    Out.Add(uint32_t{ kSkyInputs - 1 }); // the whole sky
    Out.Add(uint32_t{ 0 });
    Out.Add(uint32_t{ 1 });
    Out.Add(uint32_t{ UINT32_MAX });
    Out.Add(uint16_t{ 1 }); // clusters of the sky
    Out.Add(uint16_t{ 2 }); // of the system
    Out.Add(uint16_t{ 1 }); // and of nothing
    Out.Fill<uint16_t>(kSystems, 0);
    Out.Align(kBlockAlignment);
    Out.Fill<uint8_t>(kLightmapClusters * kQuads, kClusterDirection);
    Out.Fill<uint8_t>(kLightmapClusters * kPixels / 2, kPackedRoots);
    Out.Align(sizeof(uint32_t));

    for (const size_t Axis : { 0, 1 })
    {
        for (const auto& Pixel : kFirstPixels)
        {
            Out.Add(Pixel[Axis]);
        }
    }

    Out.Fill<uint32_t>(kQuads, 0xFF80FF80); // straight up
    Out.Align(kBlockAlignment);
    Out.Fill<uint8_t>(kBlockAlignment, 0);

    return Out;
}

static Writer MakeInputWorkspace(void)
{
    static constexpr int32_t kClusters = 2;
    static constexpr int32_t kInnerNodes = 1;
    static constexpr int32_t kFours = 3; // samples, in fours

    Writer Out;
    Enlighten::InputWorkspaceHeader Header{};
    Header.m_Signature = Enlighten::kInputWorkspaceSignature;
    Header.m_SampleCount = kFours * 4;
    Header.m_ClusterCount = kClusters;
    Header.m_NodeCount = kClusters + kInnerNodes;
    Out.Add(Header);

    Out.Align(kBlockAlignment);
    Header.m_SampleOffset = static_cast<int32_t>(Out.size());
    Out.Fill<uint32_t>(kFours * 4, 0x7F00FF00);
    Out.Align(kBlockAlignment);
    Header.m_ClusterOffset = static_cast<int32_t>(Out.size());
    Out.Fill<float>(kClusters * 8, 1.0f);
    Header.m_BlockOffset = static_cast<int32_t>(Out.size());
    Out.Fill<float>(8, 1.0f);
    Out.Align(kBlockAlignment);
    Header.m_ClusterStartsOffset = static_cast<int32_t>(Out.size());
    Out.Add(int32_t{ 0 });
    Out.Add(int32_t{ 1 });
    Out.Add(kFours);
    Out.Align(kBlockAlignment);
    Header.m_TreeOffset = static_cast<int32_t>(Out.size());
    Out.Add(Enlighten::ClusterTreeHeader{ Enlighten::kClusterTreeSignature, Enlighten::kClusterTreeVersion, kClusters, kInnerNodes });
    Out.Add(uint8_t{ 1 }); // the clusters' sizes, in fours
    Out.Add(uint8_t{ 2 });
    Out.Fill<uint8_t>(kInnerNodes + kClusters + kInnerNodes, 0);
    Out.Align(kBlockAlignment);
    Out.Set(0, Header);

    return Out;
}

static Writer MakeClusterList(uint32_t Count, size_t RecordSize)
{
    Writer Out;
    Out.Add(Enlighten::ClusterListHeader{ Count, {} });
    Out.Fill<uint8_t>(Count * RecordSize, 0x3F);

    return Out;
}

static Writer MakeClusterMaterials(void)
{
    static constexpr uint32_t kSamples = 5;

    Writer Out;
    Enlighten::ClusterMaterialsHeader Header{};
    Header.m_KeyCount = 1;
    Header.m_ClusterCount = 2;
    Header.m_SampleCount = kSamples;
    Out.Add(Header);

    Out.Align(kBlockAlignment);
    Header.m_KeyOffset = static_cast<uint32_t>(Out.size());
    Out.Add(uint64_t{ 0x40000 });
    Out.Align(kBlockAlignment);
    Header.m_CountOffset = static_cast<uint32_t>(Out.size());
    Out.Add(uint16_t{ 1 });
    Out.Add(uint16_t{ 2 });
    Out.Align(kBlockAlignment);
    Header.m_PartOffset = static_cast<uint32_t>(Out.size());
    Out.Fill<uint32_t>(3, 0);
    Header.m_TexelOffset = static_cast<uint32_t>(Out.size());
    Out.Fill<uint32_t>(kSamples, 0);
    Header.m_WeightOffset = static_cast<uint32_t>(Out.size());
    Out.Fill<uint16_t>(kSamples, 0x0101);
    Header.m_Size = static_cast<uint32_t>(Out.size());
    Out.Set(0, Header);

    return Out;
}

static Writer MakeMaterialGuids(void)
{
    Writer Out;
    Enlighten::MaterialGuidsHeader Header{};
    Header.m_InstanceCount = Header.m_RangeCount = Header.m_GeometryCount = Header.m_MaterialCount = 1;
    Out.Add(Header);

    Out.Align(sizeof(uint64_t));
    Header.m_InstanceOffset = static_cast<uint32_t>(Out.size());
    Out.Add(Enlighten::MaterialGuidsHeader::Instance{ { 0x1234567800000100, 0 }, 0, 0, 0 });
    Header.m_RangeOffset = static_cast<uint32_t>(Out.size());
    Out.Add(Enlighten::MaterialGuidsHeader::Range{ 1, 0 });
    Header.m_GeometryOffset = static_cast<uint32_t>(Out.size());
    Out.Fill<uint32_t>(8, 0);
    Header.m_MaterialOffset = static_cast<uint32_t>(Out.size());
    Out.Fill<uint32_t>(6, 0);
    Header.m_Size = static_cast<uint32_t>(Out.size());
    Out.Set(0, Header);

    return Out;
}

static Writer MakeResampling(void)
{
    Writer Out;
    Out.Add(Enlighten::ResamplingHeader{ Enlighten::kResamplingSignature, Enlighten::kResamplingVersion, 2, 2, 3, {} });
    Out.Add(uint16_t{ 1 });
    Out.Add(uint16_t{ 2 });
    Out.Align(kBlockAlignment);
    Out.Fill<uint64_t>(3, 0);
    Out.Align(kBlockAlignment);
    Out.Add(Enlighten::ResamplingHeader::SinglePixel{ 3, 1, 1 });
    Out.Add(Enlighten::ResamplingHeader::SinglePixel{ 0, 0, 0 });
    Out.Align(kBlockAlignment);
    Out.Add(uint32_t{ 0 });
    Out.Add(uint32_t{ 2 }); // one group of pixels, with both clusters
    Out.Align(kBlockAlignment);

    return Out;
}

// Three rings: straight up, four places around, straight down. Six places make two blocks of four. The two clusters share a byte.
static Writer MakeVisibility(void)
{
    static constexpr uint8_t kPlaces[6] = { 0x0F, 0x0F, 0x0C, 0x00, 0x03, 0x00 };

    Writer Out;
    Enlighten::VisibilityHeader Header{};
    Header.m_Signature = Enlighten::kVisibilitySignature;
    Header.m_Version = Enlighten::kVisibilityVersion;
    Header.m_SystemId = kSystemId;
    Header.m_ClustersPerByte = 4;
    Header.m_PlacesPerBlock = 4;
    Header.m_BlockCount = 2;
    Header.m_PlaceCount = 8;
    Header.m_UsedPlaceCount = 6;
    Header.m_RingCount = 3;
    Header.m_FirstOfRing[1] = 1;
    Header.m_FirstOfRing[2] = 5;
    Header.m_CountOfRing[0] = 1;
    Header.m_CountOfRing[1] = 4;
    Header.m_CountOfRing[2] = 1;
    Header.m_BlockTableOffset = sizeof(Header);
    Header.m_BlockOffset = sizeof(Header) + 2 * sizeof(uint32_t);
    Header.m_BlockSize = 9;
    Out.Add(Header);
    Out.Add(uint32_t{ 0 });
    Out.Add(uint32_t{ 5 });

    Out.Add(uint8_t{ 128 + 2 }); // the first two are the same
    Out.Add(kPlaces[0]);
    Out.Add(uint8_t{ 2 }); // and two as they are
    Out.Add(kPlaces[2]);
    Out.Add(kPlaces[3]);
    Out.Add(uint8_t{ 1 });
    Out.Add(kPlaces[4]);
    Out.Add(uint8_t{ 128 + 1 }); // and here it ends: two places of the last block are not in use
    Out.Add(kPlaces[5]);
    Out.Align(kBlockAlignment);

    return Out;
}

/** @brief A header and its blocks behind it, each on a border of 16. */
template <typename T>
static Writer MakePart(const T& Header, std::initializer_list<const Writer*> Blocks)
{
    Writer Out;
    Out.Add(Header);

    for (const Writer* Block : Blocks)
    {
        Out.Align(kBlockAlignment);
        Out.Append(*Block);
    }

    Out.Align(kBlockAlignment);

    return Out;
}

static void AddFileBlock(Writer& Out, const Writer& Block)
{
    Out.Add(uint32_t{ 1 });
    Out.Add(static_cast<uint32_t>(Block.size()));
    Out.Append(Block);
}

static Writer MakeSystemFile(void)
{
    using Enlighten::RadDataType;

    const Writer Radiosity = MakeRadiosity();
    const Writer Resampling = MakeResampling();
    Enlighten::RadSystemCore Core{};
    Core.m_SystemId = kSystemId;
    Core.m_OutputWidth = 4;
    Core.m_OutputHeight = 2;
    Core.m_bHasDirectionalData = 1;
    Core.m_RadiosityPrecomp = MakeBlock(RadDataType::Radiosity, Radiosity.size());
    Core.m_ResamplingData = MakeBlock(RadDataType::Resampling, Resampling.size());
    const Writer CorePart = MakePart(Core, { &Radiosity, &Resampling });

    const Writer Input = MakeInputWorkspace();
    const Writer List22 = MakeClusterList(2, 16);
    const Writer List23 = MakeClusterList(2, 32);
    Enlighten::InputWorkspace Workspace{};
    Workspace.m_SystemId = kSystemId;
    Workspace.m_InputWorkspacePrecomp = MakeBlock(RadDataType::InputWorkspace, Input.size());
    Workspace.m_ProjectedPointData = MakeBlock(RadDataType::ProjectedPoints, 0);
    Workspace.m_Unknown30 = MakeBlock(RadDataType::InputUnknown22, List22.size());
    Workspace.m_ClusterProbeSampleBounceData = MakeBlock(RadDataType::InputUnknown23, List23.size());
    const Writer InputPart = MakePart(Workspace, { &Input, &List22, &List23 });

    const Writer Visibility = MakeVisibility();

    const Writer Clusters = MakeClusterMaterials();
    const Writer Guids = MakeMaterialGuids();
    Enlighten::ClusterAlbedoWorkspaceMaterialData Material{};
    Material.m_SystemId = kSystemId;
    Material.m_ClusterMaterials = MakeBlock(RadDataType::ClusterMaterials, Clusters.size());
    Material.m_MaterialGuids = MakeBlock(RadDataType::MaterialGuids, Guids.size());
    const Writer MaterialPart = MakePart(Material, { &Clusters, &Guids });

    Writer Data;
    Data.Add(uint32_t{ 4 });
    Data.Add(uint32_t{ 2 });
    Data.Align(kBlockAlignment);
    const auto SizeTableLength = static_cast<int32_t>(Data.size());
    Data.Append(CorePart);
    Data.Append(InputPart);
    Data.Append(Visibility);
    Data.Append(MaterialPart);

    Writer Normals;
    Normals.Add(uint32_t{ 4 });
    Normals.Add(uint32_t{ 2 });
    Normals.Fill<uint32_t>(8, 0x0080FF80);
    Normals.Align(kBlockAlignment);

    Writer Transforms;
    Transforms.Add(Enlighten::SystemDataBlock::UvTransform{ { 0.5f, 0, 0, 0.25f, 0.125f, 0 } });

    Writer Dependencies;
    Dependencies.Add(kSystemId);
    Dependencies.Add(Geo::kEnvironmentGuid);

    Writer Out;
    Out.Add(Enlighten::kPrecomputedFileMagic);
    Out.Add(Enlighten::SystemDataBlock::Versions{});
    Out.Add(kSystemId);
    Out.Add(int32_t{ 1 });
    Out.Add(SizeTableLength);
    Out.Add(int32_t{ 1 });
    Out.Add(static_cast<int32_t>(CorePart.size()));
    Out.Add(static_cast<int32_t>(InputPart.size()));
    Out.Add(static_cast<int32_t>(Visibility.size()));
    Out.Add(static_cast<int32_t>(MaterialPart.size()));
    Out.Add(int32_t{ 1 });
    Out.Add(static_cast<int32_t>(Normals.size()));
    Out.Add(int32_t{ 1 });
    Out.Add(int32_t{ 2 });
    AddFileBlock(Out, Data);
    AddFileBlock(Out, Normals);
    AddFileBlock(Out, Transforms);
    AddFileBlock(Out, Dependencies);

    return Out;
}

// ---- a set of three probes ------------------------------------------------------------------------------------------

static constexpr int32_t kProbes = 3;
static constexpr int32_t kVirtualProbes = 2;

static Writer MakeProbeSetBlock(void)
{
    static constexpr uint16_t kSystems = 3;
    static constexpr uint16_t kClusters = 5;
    static constexpr uint8_t kCoefficients = 4;

    Writer Out;
    Out.Add(Enlighten::ProbeSetHeader{ Enlighten::kProbeSetSignature, Enlighten::kProbeSetVersion, kProbes, kSystems, 0 });
    const size_t First = Out.size();
    Out.Fill(kProbes, Enlighten::ProbeSetHeader::Probe{ kClusters, kCoefficients, 0, kSystems, 0, 1.0f, 0 });
    Out.Fill(kSystems, kSystemId);
    Out.Fill<int32_t>(kSystems, kClusters);
    Out.Align(sizeof(uint64_t));
    Out.Fill<uint64_t>(kSystems + 1, 0);
    Out.Align(kBlockAlignment);

    for (size_t Probe = 0; Probe < kProbes; ++Probe)
    {
        const size_t Record = First + Probe * sizeof(Enlighten::ProbeSetHeader::Probe);
        Out.Set(Record + offsetof(Enlighten::ProbeSetHeader::Probe, m_DataOffset), static_cast<uint32_t>(Out.size() - Record));
        Out.Fill<uint8_t>(size_t{ kClusters } * kCoefficients, 9);
        Out.Align(kBlockAlignment);
        Out.Fill<uint16_t>(kCoefficients, 1);
        Out.Fill<uint32_t>(kClusters, 2);
        Out.Fill<uint16_t>(kSystems, 3);
        Out.Align(kBlockAlignment);
    }

    return Out;
}

/**
 * @brief One group: the first probe sees the whole sky, the second the first cluster of the system without a direction, the third nothing.
 */
static Writer MakeEntireProbeSetBlock(void)
{
    static constexpr uint16_t kSystems = 2;
    static constexpr uint16_t kClusters = 5; // the sky, and four of the system
    static constexpr size_t kGapBeforeWeights = 14;
    static constexpr uint8_t kWeights[kProbes][(kClusters + 1) / 2] = { { 0x0F, 0, 0 }, { 0xF0, 0, 0 }, { 0, 0, 0 } };

    Writer Out;
    Out.Add(Enlighten::EntireProbeSetHeader{ Enlighten::kProbeSetSignature, Enlighten::kProbeSetVersion, 1, kSystems });
    const size_t Record = Out.Add(Enlighten::EntireProbeSetHeader::ProbeGroup{ kProbes, kClusters, kSystems, 2, 2, 0, 0 });
    Out.Add(Geo::kEnvironmentGuid);
    Out.Add(kSystemId);
    Out.Add(kSkyInputs);
    Out.Add(kSystemInputs);
    Out.Align(kBlockAlignment);
    Out.Set(Record + offsetof(Enlighten::EntireProbeSetHeader::ProbeGroup, m_DataOffset), static_cast<int32_t>(Out.size() - Record));

    Out.Fill<uint16_t>(kClusters, UINT16_MAX);
    Out.Align(sizeof(uint32_t));
    Out.Add(uint32_t{ kSkyInputs - 1 }); // the whole sky
    Out.Add(uint32_t{ 0 });
    Out.Fill<uint32_t>(3, 1);
    Out.Add(uint16_t{ 1 }); // clusters of the sky
    Out.Add(uint16_t{ 4 }); // of the system
    Out.Fill<uint16_t>(kSystems, 0);
    Out.Fill<uint8_t>(kGapBeforeWeights, 0);
    Out.Add(kWeights);

    for (int32_t Probe = 0; Probe < kProbes; ++Probe)
    {
        Out.Add(kClusterDirection);
        Out.Fill<uint8_t>(kClusters - 1, 0);
    }

    Out.Align(sizeof(uint32_t));

    for (int32_t Probe = 0; Probe < kProbes; ++Probe)
    {
        Out.Add(Probe);
    }

    Out.Align(kBlockAlignment);
    Out.Fill<uint8_t>(kBlockAlignment, 0);

    return Out;
}

static Writer MakeOctreeBlock(void)
{
    Writer Out;
    Enlighten::ProbeOctreeHeader Header{};
    Header.m_Signature = Enlighten::kProbeOctreeSignature;
    Header.m_Version = Enlighten::kProbeSetVersion;
    Header.m_NodeCount = 1;
    Header.m_EnvironmentValues = 1;
    Header.m_ProbeCount = Header.m_ProbesOfLevel[0] = kProbes;
    Header.m_VirtualProbeCount = Header.m_VirtualProbesOfLevel[0] = kVirtualProbes;
    Out.Add(Header);
    Out.Fill<float>(8, 0.5f); // five values, in fours
    Enlighten::ProbeOctreeHeader::Node Root{};
    std::ranges::fill(Root.m_Children, Enlighten::ProbeOctreeHeader::Node::kNoChild);
    Out.Add(Root);
    Out.Add(Enlighten::ProbeOctreeHeader::VirtualProbe{ 0, 1 });
    Out.Add(Enlighten::ProbeOctreeHeader::VirtualProbe{ 2, kProbes });

    return Out;
}

static Writer MakeProbeListBlock(uint32_t Signature, int32_t Count, size_t RecordSize)
{
    Writer Out;
    Out.Add(Enlighten::ProbeListHeader{ Signature, Enlighten::kProbeSetVersion, Count });
    Out.Fill<uint8_t>(static_cast<size_t>(Count) * RecordSize, 0);

    return Out;
}

static Writer MakeProbeSetFile(void)
{
    using Enlighten::RadDataType;

    Enlighten::RadProbeSetMetaData Meta{};
    Meta.m_ProbeSetId = { 0, 77 };
    Meta.m_NumProbes = kProbes;
    Meta.m_NumProbesOutput = kProbes + kVirtualProbes;
    Meta.m_ShOrder = 4;
    std::iota(Meta.m_CoefficientOrder.begin(), Meta.m_CoefficientOrder.end(), uint8_t{ 0 });
    Meta.m_ShAxes[0][0] = Meta.m_ShAxes[1][1] = Meta.m_ShAxes[2][2] = 1.0f;

    Writer Out;
    Out.Add(Enlighten::kPrecomputedFileMagic);
    Out.Add(Enlighten::kProbeSetVersion);
    Out.Add(Meta);

    const auto AddBlock = [&Out](RadDataType Type, const Writer& Block)
    {
        Out.Add(Type);
        Out.Add(uint16_t{ 1 });
        Out.Add(static_cast<int32_t>(Block.size()));
        Out.Append(Block);
    };

    AddBlock(RadDataType::ProbeSet, MakeProbeSetBlock());
    AddBlock(RadDataType::EntireProbeSet, MakeEntireProbeSetBlock());
    AddBlock(RadDataType::OctreeInterpolation, MakeOctreeBlock());
    AddBlock(RadDataType::ProbeVisibility, MakeProbeListBlock(Enlighten::kProbeVisibilitySignature, 1, 96));
    AddBlock(RadDataType::ProbeSetDebug, MakeProbeListBlock(Enlighten::kProbeDebugSignature, kProbes, sizeof(float)));

    return Out;
}

// ---- the tests ------------------------------------------------------------------------------------------------------

static void TestGuid(void)
{
    CHECK(Geo::GeoGuid{} == Geo::kInvalidGuid);
    CHECK((Geo::GeoGuid{ 1, 9 } < Geo::GeoGuid{ 2, 0 })); // the first half counts first
    CHECK((Geo::GeoGuid{ 1, 2 } < Geo::GeoGuid{ 1, 3 }));

    // As the words of a file: a number, the hash of the level, two zeros.
    static constexpr uint32_t kWords[4] = { 3, 0x12345678, 0, 0 };
    Geo::GeoGuid Id;
    memcpy(&Id, kWords, sizeof(Id));
    CHECK(Id == kSystemId);

    // libtp's own files have the upper words first.
    CHECK((tp::gi::SwappedGuid{ { 0x12345678, 3, 0, 0 } }.Get() == kSystemId));
}

static void TestStream(void)
{
    static constexpr uint8_t kBytes[6] = { 1, 0, 0, 0, 5, 6 };
    Geo::GeoMemoryStream Stream(kBytes);

    CHECK(Stream.ReadValue<uint32_t>() == 1);
    CHECK(Stream.GetPosition() == 4 && !Stream.IsAtEnd() && Stream.IsOk());

    uint8_t Rest[4] = {};
    CHECK(Stream.Read(Rest, 0, 4) == 0 && Stream.IsOk());
    CHECK(Stream.Read(Rest, sizeof(uint8_t), 4) == 2); // only two are left
    CHECK(Rest[0] == 5 && Rest[1] == 6 && Rest[2] == 0);
    CHECK(Stream.IsAtEnd() && !Stream.IsOk());

    Geo::GeoMemoryStream Other(kBytes);
    CHECK(Other.SetPosition(sizeof(kBytes)) && Other.IsAtEnd());
    CHECK(!Other.SetPosition(sizeof(kBytes) + 1) && Other.GetPosition() == sizeof(kBytes));

    uint8_t Other6[sizeof(kBytes)] = {};
    Geo::GeoMemoryStream Huge(kBytes);
    CHECK(Huge.Read(Other6, 2, ~uint64_t{ 0 } / 2 + 2) == 3 && !Huge.IsOk()); // 2 times that wraps around to 2
}

static const char* LoadSystem(std::span<const uint8_t> File, uint32_t Wanted = Enlighten::SystemDataBlock::Part_All)
{
    Geo::GeoMemoryStream Stream(File);
    Enlighten::SystemDataBlock System;
    const char* Problem = System.Load(Stream, Wanted);

    return Problem != nullptr ? Problem : System.FindFault();
}

static const char* LoadProbes(std::span<const uint8_t> File, uint32_t Parts = Enlighten::ProbeSetPart_All)
{
    Geo::GeoMemoryStream Stream(File);
    Enlighten::ProbeSetFile Probes;
    const char* Problem = Probes.Load(Stream, Parts);

    return Problem != nullptr ? Problem : Probes.FindFault();
}

static void TestSystem(void)
{
    const Writer File = MakeSystemFile();
    Geo::GeoMemoryStream Stream(File.GetSpan());
    Enlighten::SystemDataBlock System;
    const char* Problem = System.Load(Stream);

    if (Problem != nullptr)
    {
        printf("the system was refused: %s\n", Problem);
    }

    CHECK(Problem == nullptr);
    CHECK(Stream.IsAtEnd());

    Problem = System.FindFault();

    if (Problem != nullptr)
    {
        printf("the system has a fault: %s\n", Problem);
    }

    CHECK(Problem == nullptr);
    CHECK(System.GetId() == kSystemId);
    CHECK(System.GetLevelCount() == 1 && System.GetWidth(0) == 4 && System.GetHeight(0) == 2);
    CHECK(System.GetWidth(1) == 0 && System.GetWidth(-1) == 0);
    CHECK(System.GetRadSystemCore(1) == nullptr && System.GetRadSystemCore(-1) == nullptr);

    const Enlighten::RadSystemCore* Core = System.GetRadSystemCore(0);
    CHECK(Core != nullptr && Core->m_RadiosityPrecomp.m_Data != reinterpret_cast<void*>(kStaleAddress));
    CHECK(Core != nullptr && Core->m_Unknown40.m_Data == nullptr);

    const auto* Radiosity = Core->m_RadiosityPrecomp.Get<Enlighten::RadiosityHeader>();
    CHECK(reinterpret_cast<uintptr_t>(Radiosity) % kBlockAlignment == 0);
    CHECK(Radiosity->GetSystems().size() == 3 && Radiosity->GetSystems()[0] == Geo::kEnvironmentGuid);
    CHECK(Radiosity->GetInputSizes()[1] == 3);

    CHECK(System.GetNormalTexture(0).m_Width == 4 && System.GetNormalTexture(0).m_Pixels.size() == 32);
    CHECK(System.GetNormalTexture(1).m_Width == 0);
    CHECK(System.GetUvTransforms(0).size() == 1 && System.GetUvTransforms(0)[0].m_Values[3] == 0.25f);
    CHECK(System.GetUvTransforms(1).empty());
    CHECK(System.GetDependencies().size() == 2 && System.GetDependencies()[0] == kSystemId);
    CHECK(System.GetVisibilityData() != nullptr && System.GetVisibilityData()->m_SystemId == kSystemId);

    // Loaded once more into the same object, without the parts one can leave out.
    Geo::GeoMemoryStream Again(File.GetSpan());
    CHECK(System.Load(Again, 0) == nullptr && Again.IsAtEnd() && System.FindFault() == nullptr);
    CHECK(System.GetNormalTexture(0).m_Width == 0 && System.GetUvTransforms(0).empty() && System.GetDependencies().empty());
    CHECK(System.GetRadSystemCore(0) != nullptr);

    // What it hands out has to survive a move: the solver keeps the addresses.
    const void* Before = System.GetRadSystemCore(0)->m_RadiosityPrecomp.m_Data;
    const Enlighten::SystemDataBlock Moved = std::move(System);
    CHECK(Moved.GetRadSystemCore(0)->m_RadiosityPrecomp.m_Data == Before && Moved.FindFault() == nullptr);
}

static void TestProbeSet(void)
{
    const Writer File = MakeProbeSetFile();
    Geo::GeoMemoryStream Stream(File.GetSpan());
    Enlighten::ProbeSetFile Probes;
    const char* Problem = Probes.Load(Stream, Enlighten::ProbeSetPart_All);
    Problem = Problem != nullptr ? Problem : Probes.FindFault();

    if (Problem != nullptr)
    {
        printf("the probe set was refused: %s\n", Problem);
    }

    CHECK(Problem == nullptr && Stream.IsAtEnd());
    CHECK((Probes.GetCore().m_MetaData.m_ProbeSetId == Geo::GeoGuid{ 0, 77 }));
    CHECK(Probes.GetCore().m_ProbeSetPrecomp.m_Data != nullptr && Probes.GetCore().m_ProbeSetDebugData.m_Data != nullptr);

    // The game leaves two of the five blocks in the file.
    Geo::GeoMemoryStream Again(File.GetSpan());
    CHECK(Probes.Load(Again) == nullptr && Again.IsAtEnd() && Probes.FindFault() == nullptr);
    CHECK(Probes.GetCore().m_ProbeSetPrecomp.m_Data == nullptr && Probes.GetCore().m_ProbeSetDebugData.m_Data == nullptr);
    CHECK(Probes.GetCore().m_EntireProbeSetPrecomp.m_Type == Enlighten::RadDataType::EntireProbeSet);
    CHECK(Probes.GetCore().m_InterpolationData.m_Data != nullptr && Probes.GetCore().m_VisibilityData_maybe.m_Data != nullptr);
}

/** @brief A file cut off anywhere has to be refused, and one with any byte changed must at least not lead outside of it. */
static void TestDamage(const Writer& File, const char* (*Load)(std::span<const uint8_t>, uint32_t), uint32_t Parts)
{
    static constexpr uint8_t kChanges[] = { 0x01, 0x80, 0xFF };

    size_t Accepted = 0;

    for (size_t Size = 0; Size < File.size(); ++Size)
    {
        // A copy of its own, so that a reader that goes too far leaves the allocation.
        const std::vector<uint8_t> Cut(File.GetSpan().begin(), File.GetSpan().begin() + static_cast<ptrdiff_t>(Size));
        Accepted += Load(Cut, Parts) == nullptr ? 1 : 0;
    }

    CHECK(Accepted == 0);

    std::vector<uint8_t> Changed(File.GetSpan().begin(), File.GetSpan().end());
    size_t Refused = 0;

    for (size_t Position = 0; Position < Changed.size(); ++Position)
    {
        for (const uint8_t Change : kChanges)
        {
            Changed[Position] ^= Change;
            Refused += Load(Changed, Parts) != nullptr ? 1 : 0;
            Changed[Position] ^= Change;
        }
    }

    CHECK(Refused > 0);
    CHECK(Load(Changed, Parts) == nullptr);
}

static void TestLayouts(void)
{
    using Enlighten::RadDataType;

    // One fault at a time, each in a block that is otherwise right.
    Writer Radiosity = MakeRadiosity();
    CHECK(Enlighten::FindFault(RadDataType::Radiosity, Radiosity.GetSpan()) == nullptr);
    Radiosity.Fill<uint8_t>(kBlockAlignment, 0);
    CHECK(Enlighten::FindFault(RadDataType::Radiosity, Radiosity.GetSpan()) != nullptr); // something behind the end

    Radiosity = MakeRadiosity();
    Radiosity.Set(offsetof(Enlighten::RadiosityHeader, m_PixelCount), uint32_t{ 7 });
    CHECK(Enlighten::FindFault(RadDataType::Radiosity, Radiosity.GetSpan()) != nullptr);

    Radiosity = MakeRadiosity();
    Radiosity.Set(offsetof(Enlighten::RadiosityHeader, m_Width), uint16_t{ 2 });
    CHECK(Enlighten::FindFault(RadDataType::Radiosity, Radiosity.GetSpan()) != nullptr); // pixels outside

    Writer Input = MakeInputWorkspace();
    CHECK(Enlighten::FindFault(RadDataType::InputWorkspace, Input.GetSpan()) == nullptr);
    Input.Set(offsetof(Enlighten::InputWorkspaceHeader, m_SampleCount), int32_t{ 11 });
    CHECK(Enlighten::FindFault(RadDataType::InputWorkspace, Input.GetSpan()) != nullptr);

    Writer Resampling = MakeResampling();
    CHECK(Enlighten::FindFault(RadDataType::Resampling, Resampling.GetSpan()) == nullptr);
    Resampling.Set(offsetof(Enlighten::ResamplingHeader, m_WeightedPixelCount), int32_t{ 4 });
    CHECK(Enlighten::FindFault(RadDataType::Resampling, Resampling.GetSpan()) != nullptr);

    CHECK(Enlighten::FindFault(RadDataType::RegularInterpolation, Input.GetSpan()) != nullptr); // no file has one
    CHECK(Enlighten::FindFault(RadDataType::Radiosity, {}) != nullptr);
}

static void TestUvMap(void)
{
    using tp::gi::LightmapUvMap;

    Writer File;
    LightmapUvMap Header{};
    Header.m_Magic = LightmapUvMap::kMagic;
    Header.m_Version = LightmapUvMap::kVersion;
    Header.m_SystemId = { { 0x12345678, 3, 0, 0 } };
    Header.m_InstanceCount = 2;
    Header.m_ShapeCount = 2;
    Header.m_VertexCount = 5;
    File.Add(Header);

    LightmapUvMap::Instance Mesh{};
    Mesh.m_SharedWith = LightmapUvMap::kOwnUvs;
    Mesh.m_VertexCount = 5;
    Mesh.m_ShapeCount = 2;
    Header.m_InstanceOffset = static_cast<uint32_t>(File.Add(Mesh));
    Mesh.m_SharedWith = 0;
    const size_t Second = File.Add(Mesh);
    Header.m_ShapeOffset = static_cast<uint32_t>(File.Add(uint32_t{ 2 }));
    File.Add(uint32_t{ 3 });
    File.Align(kBlockAlignment);
    Header.m_UvOffset = static_cast<uint32_t>(File.size());
    File.Fill(5, LightmapUvMap::Uv{ 0.5f, 0.25f });
    Header.m_NameOffset = static_cast<uint32_t>(File.size());
    File.Add("a_system");
    File.Set(0, Header);

    const LightmapUvMap* Map = LightmapUvMap::Open(File.GetSpan());
    CHECK(Map != nullptr);
    CHECK(Map != nullptr && Map->GetInstances().size() == 2 && Map->GetShapes()[1] == 3 && Map->GetUvs()[4].m_V == 0.25f);
    CHECK(Map != nullptr && Map->m_SystemId.Get() == kSystemId && strcmp(Map->GetName(), "a_system") == 0);

    CHECK(LightmapUvMap::Open(File.GetSpan().first(File.size() - 1)) == nullptr); // the name's end is missing
    CHECK(LightmapUvMap::Open(File.GetSpan().first(sizeof(LightmapUvMap) - 1)) == nullptr);

    File.Set(Second + offsetof(LightmapUvMap::Instance, m_SharedWith), int32_t{ 1 }); // with itself
    CHECK(LightmapUvMap::Open(File.GetSpan()) == nullptr);
}

static void TestAlbedoMap(void)
{
    using tp::gi::AlbedoMap;

    static constexpr uint16_t kRowPitch = 256;

    Writer File;
    AlbedoMap Header{};
    Header.m_Magic = AlbedoMap::kMagic;
    Header.m_Version = AlbedoMap::kVersion;
    Header.m_SystemId = { { 0x12345678, 3, 0, 0 } };
    Header.m_Width = 4;
    Header.m_Height = 2;
    Header.m_RowPitch = kRowPitch;
    Header.m_PixelOffset = sizeof(AlbedoMap);
    Header.m_PixelSize = kRowPitch * 2;
    File.Add(Header);
    File.Fill<uint8_t>(kRowPitch, 1);
    File.Fill<uint8_t>(kRowPitch, 2);

    const AlbedoMap* Map = AlbedoMap::Open(File.GetSpan());
    CHECK(Map != nullptr && Map->GetRow(1).size() == 16 && Map->GetRow(0)[15] == 1 && Map->GetRow(1)[0] == 2);
    CHECK(Map != nullptr && Map->m_SystemId.Get() == kSystemId);

    CHECK(AlbedoMap::Open(File.GetSpan().first(File.size() - 1)) == nullptr);
    File.Set(offsetof(AlbedoMap, m_Width), uint16_t{ kRowPitch });
    CHECK(AlbedoMap::Open(File.GetSpan()) == nullptr); // rows wider than their pitch
}

// ---- the solver ----------------------------------------------------------------------------------------------------

static bool IsNear(double Value, double Expected, double Tolerance)
{
    return fabs(Value - Expected) <= Tolerance * std::max(fabs(Expected), 1.0e-6);
}

static void TestHash(void)
{
    static constexpr uint32_t kStart = 0xDEADBEEF;
    CHECK(Geo::HashWords(nullptr, 0, 0) == kStart); // from lookup3's own notes, as is the next one
    CHECK(Geo::HashWords(nullptr, 0, kStart) == 0xBD5B7DDE);

    // A word more, less or changed gives another number.
    const uint32_t Words[] = { 1, 2, 3, 4, 5, 6, 7 };
    const uint32_t Changed[] = { 1, 2, 3, 4, 5, 6, 8 };
    CHECK(Geo::HashWords(Words, 7, 0) != Geo::HashWords(Words, 6, 0));
    CHECK(Geo::HashWords(Words, 7, 0) != Geo::HashWords(Changed, 7, 0));
    CHECK(Geo::HashWords(Words, 7, 0) != Geo::HashWords(Words, 7, 1));
}

static uint16_t PackHalf(float Value)
{
    return static_cast<uint16_t>(_mm_extract_epi16(Enlighten::PackHalf4(Enlighten::Float4::Splat(Value)), 0));
}

static void TestNumbers(void)
{
    CHECK(PackHalf(1.0f) == 0x3C00);
    CHECK(PackHalf(-2.0f) == 0xC000);
    CHECK(PackHalf(65504.0f) == 0x7BFF);
    CHECK(PackHalf(1.0e9f) == 0x7C00);
    CHECK(PackHalf(5.9604645e-8f) == 0x0001); // 2^-24, the smallest

    static constexpr uint32_t kInfinity = 0x7C00;
    static constexpr uint32_t kSign = 0x8000;
    uint32_t Wrong = 0;

    for (uint32_t Half = 0; Half < kInfinity; ++Half)
    {
        for (const uint32_t Bits : { Half, Half | kSign })
        {
            const __m128i Before = _mm_set1_epi16(static_cast<int16_t>(Bits));
            const __m128i After = Enlighten::PackHalf4(Enlighten::UnpackHalf4(Before));
            Wrong += static_cast<uint32_t>(_mm_extract_epi16(After, 0)) != Bits ? 1 : 0;
        }
    }

    CHECK(Wrong == 0);

    for (int Byte = 0; Byte <= UINT8_MAX; ++Byte)
    {
        const uint8_t Value = static_cast<uint8_t>(Byte);
        const Enlighten::PackedColour Before{ Value, Value, Value, Value };
        const Enlighten::PackedColour Colour = Enlighten::PackedColour::Pack(Before.Unpack());
        Wrong += Colour.m_Red != Value || Colour.m_Alpha != Value ? 1 : 0;
    }

    CHECK(Wrong == 0);
}

/** @brief A square of floor, 2 units wide, around the origin; one cluster of 16 samples that look up. */
class Floor
{
public:
    static constexpr int32_t kFours = 4;
    static constexpr int32_t kSamples = kFours * 4;
    static constexpr float kHalfWidth = 1.0f;

    Floor(void)
    {
        Writer Out;
        Enlighten::InputWorkspaceHeader Header{};
        Header.m_Signature = Enlighten::kInputWorkspaceSignature;
        Header.m_SampleCount = kSamples;
        Header.m_ClusterCount = 1;
        Header.m_NodeCount = 2;
        Header.m_BoxMin[0] = Header.m_BoxMin[2] = -kHalfWidth;
        Header.m_BoxMax[0] = Header.m_BoxMax[2] = kHalfWidth;
        Out.Add(Header);

        Out.Align(kBlockAlignment);
        Header.m_SampleOffset = static_cast<int32_t>(Out.size());

        for (uint32_t Sample = 0; Sample < kSamples; ++Sample)
        {
            static constexpr uint8_t kNormal[4] = { 127, 254, 127, 0 };
            const uint8_t X = static_cast<uint8_t>(Sample % 4 * 85);
            const uint8_t Z = static_cast<uint8_t>(Sample / 4 * 85);
            Out.Add(std::array<uint8_t, 4>{ X, 0, Z, kNormal[Sample % 4] });
        }

        const Enlighten::InputWorkspaceHeader::Bounds Bounds = { { -kHalfWidth, 0.0f, -kHalfWidth }, 0x007FFE7F,
                                                                 { kHalfWidth, 0.0f, kHalfWidth }, 0x007FFE7F };
        Header.m_ClusterOffset = static_cast<int32_t>(Out.size());
        Out.Add(Bounds);
        Header.m_BlockOffset = static_cast<int32_t>(Out.size());
        Out.Add(Bounds);
        Header.m_ClusterStartsOffset = static_cast<int32_t>(Out.size());
        Out.Add(int32_t{ 0 });
        Out.Add(kFours);
        Out.Align(kBlockAlignment);
        Header.m_TreeOffset = static_cast<int32_t>(Out.size());
        Out.Add(Enlighten::ClusterTreeHeader{ Enlighten::kClusterTreeSignature, Enlighten::kClusterTreeVersion, 1, 1 });
        Out.Add(uint8_t{ kFours }); // the size of the cluster
        Out.Add(uint8_t{ 1 });      // the root has one child
        Out.Add(uint8_t{ 255 });    // that counts in full
        Out.Add(uint8_t{ 0 });
        Out.Align(kBlockAlignment);
        Out.Set(0, Header);

        m_Data = Geo::AlignedBytes(Out.size());
        memcpy(m_Data.data(), Out.GetSpan().data(), Out.size());
        m_Workspace.m_SystemId = kSystemId;
        m_Workspace.m_InputWorkspacePrecomp = { m_Data.data(), static_cast<int32_t>(m_Data.size()), Enlighten::RadDataType::InputWorkspace,
                                                0 };
    }

    const Enlighten::InputWorkspace& Get(void) const { return m_Workspace; }

    /** @brief The middle of a sample. */
    static std::array<double, 3> GetPlace(int32_t Sample)
    {
        return { Sample % 4 * 2.0 / 3.0 - kHalfWidth, 0.0, Sample / 4 * 2.0 / 3.0 - kHalfWidth };
    }

    /** @brief The red light of one lamp on the cluster. */
    float Light(const Enlighten::InputLightBase& Lamp, const uint8_t* Visibility = nullptr) const
    {
        const Enlighten::InputLightBase* Lamps[] = { &Lamp };
        Geo::AlignedBytes Memory(Enlighten::IncidentLightingBuffer::GetSize(&m_Workspace, Enlighten::PrecisionHint::Full));
        Geo::AlignedBytes Scratch(Enlighten::GetDirectInputLightingScratchSize(Lamps));
        auto* Buffer = Enlighten::IncidentLightingBuffer::Create(Memory.data(), m_Workspace, Enlighten::PrecisionHint::Full);

        CHECK(Enlighten::DoDirectInputLighting({ &m_Workspace, Lamps, &Visibility, Buffer }, { Scratch.data(), Scratch.size() }));
        CHECK(Buffer->HasChanged());

        const float Red = Enlighten::LoadLightValue(Buffer->GetValues(), 0, Enlighten::PrecisionHint::Full).GetX();
        CHECK(Enlighten::DoDirectInputLighting({ &m_Workspace, Lamps, &Visibility, Buffer }, { Scratch.data(), Scratch.size() }));
        CHECK(!Buffer->HasChanged()); // the same lamp again: nothing to do

        return Red;
    }

private:
    Geo::AlignedBytes m_Data;
    Enlighten::InputWorkspace m_Workspace{};
};

/** @brief The mean over the samples of what Function says of their place. */
template <typename T>
static double AverageOverFloor(T Function)
{
    double Sum = 0.0;

    for (int32_t Sample = 0; Sample < Floor::kSamples; ++Sample)
    {
        Sum += Function(Floor::GetPlace(Sample));
    }

    return Sum / Floor::kSamples;
}

static void TestLamps(void)
{
    static constexpr double kTolerance = 2.0e-3; // the processor's quick reciprocal is good to 12 bits
    const Floor Ground;

    // The sun, straight down and at 60 degrees; from below it lights nothing.
    Enlighten::InputDirectionalLight Sun{};
    Sun.m_Type = Enlighten::InputLightType::Directional;
    Sun.m_ClusterVisibilityMask = UINT32_MAX;
    Sun.m_Direction[1] = -1.0f;
    Sun.m_Colour[0] = 2.0f;
    CHECK(IsNear(Ground.Light(Sun), 2.0, kTolerance));
    Sun.m_Direction[0] = 0.8660254f;
    Sun.m_Direction[1] = -0.5f;
    CHECK(IsNear(Ground.Light(Sun), 1.0, kTolerance));
    static constexpr uint8_t kHalfShadow[32] = { 51 }; // of 255
    CHECK(IsNear(Ground.Light(Sun, kHalfShadow), 0.2, kTolerance));
    Sun.m_Direction[1] = 0.5f;
    CHECK(Ground.Light(Sun) == 0.0f);

    // A lamp 2 above the floor, against the same in double precision.
    static constexpr double kHeight = 2.0;
    static constexpr double kStart = 1.0;
    static constexpr double kRange = 5.0;
    Enlighten::InputPointLight Lamp{};
    Lamp.m_Type = Enlighten::InputLightType::Point;
    Lamp.m_Position[1] = static_cast<float>(kHeight);
    Lamp.m_Colour[0] = 1.0f;
    Lamp.m_FadeStart = static_cast<float>(kStart);
    Lamp.m_Range = static_cast<float>(kRange);

    const auto GetLight = [](const std::array<double, 3>& Place)
    {
        const double Distance = sqrt(Place[0] * Place[0] + kHeight * kHeight + Place[2] * Place[2]);
        const double Way = std::clamp((Distance - kStart) / (kRange - kStart), 0.0, 1.0);
        const double Falloff = (kRange / kStart) * (kRange / kStart);

        return kHeight / Distance * (1.0 - Way * Way) / (1.0 + Falloff * Way * Way);
    };

    CHECK(IsNear(Ground.Light(Lamp), AverageOverFloor(GetLight), kTolerance));

    // Without the samples whose bits are not set.
    static constexpr uint16_t kLitSamples[8] = { 0x000F };
    const double FirstRow = (GetLight(Floor::GetPlace(0)) + GetLight(Floor::GetPlace(1)) + GetLight(Floor::GetPlace(2)) +
                             GetLight(Floor::GetPlace(3))) / Floor::kSamples;
    CHECK(IsNear(Ground.Light(Lamp, reinterpret_cast<const uint8_t*>(kLitSamples)), FirstRow, kTolerance));

    // Out of reach.
    Lamp.m_Position[1] = 5.5f;
    CHECK(Ground.Light(Lamp) == 0.0f);

    // A wide cone whose inner angle holds the whole floor is that lamp again; one that looks away gives nothing.
    Enlighten::InputSpotlight Cone{};
    Cone.m_Type = Enlighten::InputLightType::Spotlight;
    Cone.m_Position[1] = static_cast<float>(kHeight);
    Cone.m_Direction[1] = -1.0f;
    Cone.m_Colour[0] = 1.0f;
    Cone.m_FadeStart = static_cast<float>(kStart);
    Cone.m_Range = static_cast<float>(kRange);
    Cone.m_OuterAngle = 2.6f;
    Cone.m_InnerAngle = 1.6f;
    CHECK(IsNear(Ground.Light(Cone), AverageOverFloor(GetLight), kTolerance));
    Cone.m_Direction[1] = 1.0f;
    CHECK(Ground.Light(Cone) == 0.0f);
}

/** @brief A flat light against the integral that its formula stands for, added up piece by piece. */
static void TestFlatLight(void)
{
    static constexpr double kTolerance = 2.0e-3;
    static constexpr int32_t kPieces = 200;
    const Floor Ground;

    // Upright, behind the floor's edge, and a quarter of it below the floor: the horizon cuts it.
    Enlighten::InputRectangleLight Window{};
    Window.m_Type = Enlighten::InputLightType::Rectangle;
    Window.m_Position[2] = -2.0f;
    Window.m_Position[1] = 0.5f;
    Window.m_Colour[0] = 1.0f;
    Window.m_Right[0] = -1.0f; // left-handed
    Window.m_Up[1] = 1.0f;
    Window.m_Forward[2] = 1.0f;
    Window.m_Width = 3.0f;
    Window.m_Height = 2.0f;

    const auto GetLight = [&Window](const std::array<double, 3>& Place)
    {
        const double PieceArea = static_cast<double>(Window.m_Width) * Window.m_Height / (kPieces * kPieces);
        double Sum = 0.0;

        for (int32_t Piece = 0; Piece < kPieces * kPieces; ++Piece)
        {
            const double X = Window.m_Position[0] + ((Piece % kPieces + 0.5) / kPieces - 0.5) * Window.m_Width - Place[0];
            const double Y = Window.m_Position[1] + ((Piece / kPieces + 0.5) / kPieces - 0.5) * Window.m_Height - Place[1];
            const double Z = Window.m_Position[2] - Place[2];
            const double Squared = X * X + Y * Y + Z * Z;
            Sum += Y > 0.0 ? Y * -Z / (std::numbers::pi * Squared * Squared) * PieceArea : 0.0;
        }

        return Sum;
    };

    CHECK(IsNear(Ground.Light(Window), AverageOverFloor(GetLight), kTolerance));

    Window.m_Forward[2] = -1.0f; // it shines the other way
    CHECK(Ground.Light(Window) == 0.0f);

    Window.m_Forward[2] = 1.0f;
    Window.m_Right[0] = 1.0f; // right-handed: a quirk of the game that is kept
    CHECK(Ground.Light(Window) == 0.0f);
}

static void TestInputSum(void)
{
    static constexpr auto kPrecision = Enlighten::PrecisionHint::Full;
    static constexpr double kTolerance = 1.0e-3;
    const Floor Ground;
    const Enlighten::InputWorkspace& Workspace = Ground.Get();

    const auto MakeLight = [&Workspace](Geo::AlignedBytes& Memory, float Value)
    {
        Memory = Geo::AlignedBytes(Enlighten::IncidentLightingBuffer::GetSize(&Workspace, kPrecision));
        auto* Buffer = Enlighten::IncidentLightingBuffer::Create(Memory.data(), Workspace, kPrecision);
        Enlighten::StoreLightValue(Buffer->GetValues(), 0, kPrecision, Enlighten::Float4::Splat(Value));

        return Buffer;
    };

    Geo::AlignedBytes Memories[3];
    const Enlighten::IncidentLightingBuffer* Direct[] = { MakeLight(Memories[0], 1.0f), MakeLight(Memories[1], 0.5f) };
    const Enlighten::IncidentLightingBuffer* Bounce = MakeLight(Memories[2], 0.25f);
    Geo::AlignedBytes AlbedoMemory(Enlighten::AlbedoBuffer::GetSize(&Workspace));
    Geo::AlignedBytes EmissiveMemory(Enlighten::EmissiveBuffer::GetSize(&Workspace));
    auto* Albedo = Enlighten::AlbedoBuffer::Create(&Workspace, AlbedoMemory.data());
    auto* Emissive = Enlighten::EmissiveBuffer::Create(&Workspace, EmissiveMemory.data());
    Albedo->GetValues()[0] = { 255, 180, 0, 255 };
    Emissive->GetValues()[0] = { { 0, 0x3C00, 0, 0 } }; // green gives off 1

    Geo::AlignedBytes OutputMemory(Enlighten::InputLightingBuffer::GetSize(&Workspace, kPrecision));
    auto* Output = Enlighten::InputLightingBuffer::Create(OutputMemory.data(), Workspace, kPrecision);
    CHECK(Output->GetValueCount() == 3); // the cluster, the root and the one that stays 0
    CHECK(Enlighten::DoIndirectInputLighting({ &Workspace, Direct, Bounce, nullptr, Albedo, Emissive, 2.0f }, *Output));

    const double Green = 2.0 * (180.0 / 255.0) * (180.0 / 255.0) + 1.0;

    for (const size_t Index : { 0, 1 })
    {
        const Enlighten::Float4 Value = Enlighten::LoadLightValue(Output->GetValues(), Index, kPrecision);
        CHECK(IsNear(Value.GetX(), 2.0, kTolerance));
        CHECK(IsNear(Value.Splat<1>().GetX(), Green, kTolerance));
        CHECK(Value.Splat<2>().GetX() == 0.0f);
        CHECK(IsNear(Value.Splat<3>().GetX(), (2.0 + Green) / 3.0, kTolerance)); // all of it is new
    }

    CHECK(!Output->HasSettled());
    CHECK(Enlighten::DoIndirectInputLighting({ &Workspace, Direct, Bounce, nullptr, Albedo, Emissive, 2.0f }, *Output));
    CHECK(Output->HasSettled());
}

static void TestSky(void)
{
    static constexpr size_t kResolution = 16;
    static constexpr size_t kPixels = Enlighten::kCubeFaces * kResolution * kResolution;
    static constexpr auto kPrecision = Enlighten::PrecisionHint::Full;
    CHECK(Enlighten::GetEnvironmentValueCount(kResolution) == kSkyInputs + 1);

    Geo::AlignedBytes Memory(Enlighten::GetEnvironmentBufferSize(kResolution, kPrecision));
    auto* Sky = Enlighten::CreateEnvironmentInputLightingBuffer(Memory.data(), kResolution, kPrecision);
    Geo::AlignedBytes Pictures(kPixels * sizeof(Enlighten::Float4));
    auto* Values = reinterpret_cast<Enlighten::Float4*>(Pictures.data());

    for (size_t Pixel = 0; Pixel < kPixels; ++Pixel) // each face as bright as its number
    {
        Values[Pixel] = Enlighten::Float4::Splat(static_cast<float>(Pixel / (kResolution * kResolution)));
    }

    CHECK(Enlighten::SetEnvironmentLightValues(*Sky, { Values, kPixels }, kResolution));
    CHECK(!Enlighten::SetEnvironmentLightValues(*Sky, { Values, kPixels }, kResolution / 2));

    const auto GetRed = [Sky](size_t Index) { return Enlighten::LoadLightValue(Sky->GetValues(), Index, kPrecision).GetX(); };
    CHECK(GetRed(kPixels) == 0.0f);                       // the first face at half the size
    CHECK(GetRed(kPixels + 5 * 8 * 8) == 5.0f);           // and the last
    CHECK(IsNear(GetRed(kSkyInputs - 1), 2.5, 1.0e-5));   // the whole sky
    CHECK(GetRed(kSkyInputs) == 0.0f);
}

/** @brief kClusterDirection, the seventh point of a Hammersley set of 255: 6 has the bits 00000110, the other way around 96 of 256. */
static std::array<double, 3> GetClusterDirection(void)
{
    static constexpr double kHeight = 2.0 * 96.0 / 256.0 - 1.0;
    const double Radius = sqrt(1.0 - kHeight * kHeight);
    const double Angle = 2.0 * std::numbers::pi * 6.5 / 255.0;

    return { Radius * cos(Angle), Radius * sin(Angle), kHeight };
}

/** @brief Black light for the values of a system. */
static Enlighten::InputLightingBuffer* MakeInputLighting(Geo::AlignedBytes& Memory, const Geo::GeoGuid& Id, int32_t Values)
{
    static constexpr auto kPrecision = Enlighten::PrecisionHint::Full;
    const size_t Size = sizeof(Enlighten::InputLightingBuffer) + (Values + 1) * Enlighten::GetLightValueSize(kPrecision);
    Memory = Geo::AlignedBytes(Size);
    auto* Buffer = reinterpret_cast<Enlighten::InputLightingBuffer*>(Memory.data());
    *Buffer = { Id, Values, static_cast<uint32_t>(Size), 0, kPrecision };
    memset(Buffer->GetValues(), 0, Size - sizeof(*Buffer));

    return Buffer;
}

static void TestLightmap(void)
{
    static constexpr auto kPrecision = Enlighten::PrecisionHint::Full;
    static constexpr double kTolerance = 1.0e-3;
    static constexpr float kSkyLight = 3.0f;
    static constexpr float kSystemLight[] = { 1.0f, 2.0f };

    const Writer Block = MakeRadiosity();
    Geo::AlignedBytes Data(Block.size());
    memcpy(Data.data(), Block.GetSpan().data(), Block.size());
    CHECK(Enlighten::FindFault(Enlighten::RadDataType::Radiosity, Data.GetSpan()) == nullptr);

    Enlighten::RadSystemCore Core{};
    Core.m_RadiosityPrecomp = { Data.data(), static_cast<int32_t>(Data.size()), Enlighten::RadDataType::Radiosity, 1 };

    const auto MakeGrey = [](float Light, float Change) { return Enlighten::Float4(Light, Light, Light, Change); };
    Geo::AlignedBytes Memories[2];
    auto* Sky = MakeInputLighting(Memories[0], Geo::kEnvironmentGuid, kSkyInputs);
    auto* System = MakeInputLighting(Memories[1], kSystemId, kSystemInputs);
    Enlighten::StoreLightValue(Sky->GetValues(), kSkyInputs - 1, kPrecision, MakeGrey(kSkyLight, kSkyLight));
    Enlighten::StoreLightValue(System->GetValues(), 0, kPrecision, MakeGrey(kSystemLight[0], kSystemLight[0]));
    Enlighten::StoreLightValue(System->GetValues(), 1, kPrecision, MakeGrey(kSystemLight[1], kSystemLight[1]));

    static constexpr size_t kPixels = size_t{ kLightmapWidth } * kLightmapHeight;
    std::array<Enlighten::HalfColour, kPixels> Irradiance{};
    std::array<Enlighten::PackedColour, kPixels> Directions{};
    std::array<float, 3> History{};
    const Enlighten::InputLightingBuffer* Inputs[] = { nullptr, System, nullptr };
    Geo::AlignedBytes Scratch(Enlighten::GetIrradianceScratchSize(Core));
    Enlighten::IrradianceTask Task{ &Core, Inputs, Sky, Irradiance.data(), kLightmapWidth, Directions.data(), kLightmapWidth,
                                    { History }, 1.0f, 0.01f, 1.0e-4f, true };
    uint32_t Solved = 0;
    CHECK(Enlighten::SolveIrradiance(Task, { Scratch.data(), Scratch.size() }, Solved) == nullptr);
    CHECK(Solved == kPixels);

    // The roots of the weights are 15, 3, 15 and 3 of 15.
    static constexpr double kScale = kClusterScale / 65535.0;
    static constexpr double kExpected = kScale * (kSkyLight + kSystemLight[0] * 9.0 / 225.0 + kSystemLight[1]);

    const std::array<double, 3> Direction = GetClusterDirection();
    const auto ToByte = [](double Value) { return static_cast<int32_t>((Value * 0.5 + 0.5) * 255.0); };

    for (size_t Pixel = 0; Pixel < kPixels; ++Pixel)
    {
        const auto Light = Enlighten::UnpackHalf4(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(&Irradiance[Pixel])));
        CHECK(IsNear(Light.GetX(), kExpected, kTolerance));
        CHECK(abs(Directions[Pixel].m_Red - ToByte(Direction[0])) <= 1);
        CHECK(abs(Directions[Pixel].m_Green - ToByte(Direction[1])) <= 1);
        CHECK(abs(Directions[Pixel].m_Blue - ToByte(Direction[2])) <= 1);
    }

    // The same light again, nothing of it new: every pixel is kept. Then a change of 5 %, and all are solved.
    Enlighten::StoreLightValue(Sky->GetValues(), kSkyInputs - 1, kPrecision, MakeGrey(kSkyLight, 0.0f));
    Enlighten::StoreLightValue(System->GetValues(), 0, kPrecision, MakeGrey(kSystemLight[0], 0.0f));
    Enlighten::StoreLightValue(System->GetValues(), 1, kPrecision, MakeGrey(kSystemLight[1], 0.0f));
    CHECK(Enlighten::SolveIrradiance(Task, { Scratch.data(), Scratch.size() }, Solved) == nullptr);
    CHECK(Solved == 0);
    Enlighten::StoreLightValue(Sky->GetValues(), kSkyInputs - 1, kPrecision, MakeGrey(kSkyLight * 1.05f, kSkyLight * 0.05f));
    CHECK(Enlighten::SolveIrradiance(Task, { Scratch.data(), Scratch.size() }, Solved) == nullptr);
    CHECK(Solved == kPixels);

    // Light of another system in the place of this one.
    System->m_SystemId = { 1, 2 };
    CHECK(Enlighten::SolveIrradiance(Task, { Scratch.data(), Scratch.size() }, Solved) != nullptr);
    CHECK(Enlighten::SolveIrradiance(Task, { Scratch.data(), Scratch.size() / 2 }, Solved) != nullptr);
}

static void TestProbeLight(void)
{
    static constexpr auto kPrecision = Enlighten::PrecisionHint::Full;
    static constexpr float kSkyLight[] = { 4.0f, 2.0f, 1.0f };
    static constexpr float kSystemLight = 3.0f;
    static constexpr double kTolerance = 1.0e-4;

    const Writer File = MakeProbeSetFile();
    Geo::GeoMemoryStream Stream(File.GetSpan());
    Enlighten::ProbeSetFile Probes;
    CHECK(Probes.Load(Stream) == nullptr && Probes.FindFault() == nullptr);
    const Enlighten::RadProbeSetCore& Core = Probes.GetCore();

    Geo::AlignedBytes Memories[2];
    auto* Sky = MakeInputLighting(Memories[0], Geo::kEnvironmentGuid, kSkyInputs);
    auto* System = MakeInputLighting(Memories[1], kSystemId, kSystemInputs);
    Enlighten::StoreLightValue(Sky->GetValues(), kSkyInputs - 1, kPrecision,
                               Enlighten::Float4(kSkyLight[0], kSkyLight[1], kSkyLight[2], 1.0f));
    Enlighten::StoreLightValue(System->GetValues(), 0, kPrecision,
                               Enlighten::Float4(kSystemLight, kSystemLight, kSystemLight, kSystemLight));

    const Enlighten::DirectionPalette Palette(Core.m_MetaData);
    const Enlighten::InputLightingBuffer* Inputs[] = { nullptr, System };
    std::array<Enlighten::ProbeLight, kProbes + kVirtualProbes> Light{};
    std::vector<float> History(Enlighten::GetProbeHistoryCount(Core));
    Geo::AlignedBytes Scratch(Enlighten::GetProbeScratchSize(Core));
    Enlighten::EntireProbeSetTask Task{ &Core, Inputs, Sky, &Palette, Light, History, 0.01f, 1.0f };
    uint32_t Solved = 0;
    const auto Solve = [&Task, &Scratch, &Solved](void)
    { return Enlighten::SolveEntireProbeSet(Task, { Scratch.data(), Scratch.size() }, Solved); };
    CHECK(Solve() == nullptr && Solved == kProbes);

    // The first probe has the sky's light from one direction; the second light from none.
    const std::array<double, 3> Direction = GetClusterDirection();
    const double Harmonics[] = { 1.0, Direction[0], Direction[1], Direction[2] };

    for (size_t Colour = 0; Colour < Enlighten::ProbeLight::kColourCount; ++Colour)
    {
        for (size_t Number = 0; Number < Enlighten::ProbeLight::kCoefficientCount; ++Number)
        {
            const double First = kSkyLight[Colour] * Harmonics[Number];
            const double Second = Number == 0 ? kSystemLight : 0.0;
            CHECK(IsNear(Light[0].m_Coefficients[Colour][Number], First, kTolerance));
            CHECK(IsNear(Light[1].m_Coefficients[Colour][Number], Second, kTolerance));
            CHECK(Light[2].m_Coefficients[Colour][Number] == 0.0f);
            CHECK(IsNear(Light[3].m_Coefficients[Colour][Number], (First + Second) * 0.5, kTolerance)); // the virtual ones
            CHECK(IsNear(Light[4].m_Coefficients[Colour][Number], (First + Second) * 0.25, kTolerance)); // made from the other
        }
    }

    // Nothing new: kept. Then small changes, which add up until they are enough.
    Enlighten::StoreLightValue(Sky->GetValues(), kSkyInputs - 1, kPrecision,
                               Enlighten::Float4(kSkyLight[0], kSkyLight[1], kSkyLight[2], 0.0f));
    Enlighten::StoreLightValue(System->GetValues(), 0, kPrecision, Enlighten::Float4(kSystemLight, kSystemLight, kSystemLight, 0.0f));
    CHECK(Solve() == nullptr && Solved == 0);
    Enlighten::StoreLightValue(System->GetValues(), 0, kPrecision, Enlighten::Float4(kSystemLight, kSystemLight, kSystemLight, 0.04f));
    CHECK(Solve() == nullptr && Solved == 0);
    CHECK(Solve() == nullptr && Solved == kProbes);

    // Without a threshold all are solved, whatever has changed.
    Task.m_CoherenceThreshold = -1.0f;
    CHECK(Solve() == nullptr && Solved == kProbes);

    // Directions for other axes.
    Enlighten::RadProbeSetMetaData Turned = Core.m_MetaData;
    std::swap(Turned.m_ShAxes[0], Turned.m_ShAxes[1]);
    const Enlighten::DirectionPalette Other(Turned);
    Task.m_DirectionPalette = &Other;
    CHECK(!Other.IsFor(Core.m_MetaData) && Solve() != nullptr);
}

// ---- the probes' textures ----

static constexpr int32_t kSetSize = 32; // voxels, and here metres too
static constexpr int32_t kProbesPerSide = 3;

/** @brief A probe set for the textures: a node, its first part divided once more if asked for. The light grows evenly along the axes. */
struct EvenProbeSet
{
    Geo::AlignedBytes m_Octree;
    Enlighten::RadProbeSetCore m_Core{};
    std::vector<Enlighten::ProbeLight> m_Light;

    /** @brief The light as a whole of the first colour at a place. */
    static float GetLight(const std::array<float, 3>& Place) { return 100.0f + Place[0] - 0.5f * Place[1] + 0.25f * Place[2]; }

    EvenProbeSet(const Enlighten::GridPoint& Cell, bool bIsDivided)
    {
        std::map<std::array<int32_t, 3>, uint32_t> Numbers;
        const std::array<int32_t, 3> Origin = { Cell.m_X * kSetSize, Cell.m_Y * kSetSize, Cell.m_Z * kSetSize };

        const auto MakeNode = [this, &Numbers, &Origin](int32_t Step)
        {
            Enlighten::ProbeOctreeHeader::Node Node{};
            std::ranges::fill(Node.m_Children, Enlighten::ProbeOctreeHeader::Node::kNoChild);

            for (int32_t Index = 0; Index < static_cast<int32_t>(std::size(Node.m_Probes)); ++Index)
            {
                const std::array<int32_t, 3> Place = { Origin[0] + Index % kProbesPerSide * Step,
                                                       Origin[1] + Index / kProbesPerSide % kProbesPerSide * Step,
                                                       Origin[2] + Index / (kProbesPerSide * kProbesPerSide) * Step };
                const auto [Found, bIsNew] = Numbers.emplace(Place, static_cast<uint32_t>(m_Light.size()));
                Node.m_Probes[Index] = Found->second;

                if (bIsNew)
                {
                    m_Light.emplace_back().m_Coefficients[0][0] =
                        GetLight({ static_cast<float>(Place[0]), static_cast<float>(Place[1]), static_cast<float>(Place[2]) });
                }
            }

            return Node;
        };

        std::vector<Enlighten::ProbeOctreeHeader::Node> Nodes = { MakeNode(kSetSize / 2) };

        if (bIsDivided)
        {
            Nodes[0].m_Children[0] = 1;
            Nodes.push_back(MakeNode(kSetSize / 4));
        }

        Writer Out;
        Enlighten::ProbeOctreeHeader Header{};
        Header.m_Signature = Enlighten::kProbeOctreeSignature;
        Header.m_Version = Enlighten::kProbeSetVersion;
        Header.m_NodeCount = static_cast<uint16_t>(Nodes.size());
        Header.m_ProbeCount = Header.m_ProbesOfLevel[0] = static_cast<int32_t>(m_Light.size());
        Out.Add(Header);

        for (const Enlighten::ProbeOctreeHeader::Node& Node : Nodes)
        {
            Out.Add(Node);
        }

        m_Octree = Geo::AlignedBytes(Out.size());
        memcpy(m_Octree.data(), Out.GetSpan().data(), Out.size());

        Enlighten::RadProbeSetMetaData& Meta = m_Core.m_MetaData;
        Meta.m_NumProbes = Meta.m_NumProbesOutput = Header.m_ProbeCount;
        Meta.m_CellAxes[0][0] = Meta.m_CellAxes[1][1] = Meta.m_CellAxes[2][2] = static_cast<float>(kSetSize);
        std::ranges::transform(Origin, Meta.m_Origin, [](int32_t Place) { return static_cast<float>(Place); });
        m_Core.m_InterpolationData = { m_Octree.data(), static_cast<int32_t>(m_Octree.size()),
                                       Enlighten::RadDataType::OctreeInterpolation, 1 };
    }
};

/** @brief The light at a place as a pixel takes it: the block from a window, then a blend of eight texels. Nothing where no block is. */
static std::optional<float> SampleProbes(const Enlighten::PppiManager& Probes, int32_t Window, const std::array<float, 3>& Place)
{
    static constexpr int32_t kWindowSize = Enlighten::PppiManager::kWindowSize;
    static constexpr int32_t kAtlasSize = Enlighten::PppiManager::kAtlasSize;
    const auto GetTexel = [Window](float Axis) { return static_cast<int32_t>(std::floor(Axis)) >> Window & (kWindowSize - 1); };
    const int32_t Index =
        GetTexel(Place[0]) + kWindowSize * (GetTexel(Place[1]) + kWindowSize * (GetTexel(Place[2]) + kWindowSize * Window));
    const Enlighten::PppiManager::BlockReference& Block = Probes.GetIndirection()[static_cast<size_t>(Index)];

    if (Block.m_NodeSize == 0)
    {
        return std::nullopt;
    }

    int32_t First[3];
    float Share[3];

    for (size_t Axis = 0; Axis < std::size(First); ++Axis)
    {
        const float InNode = Place[Axis] / static_cast<float>(Block.m_NodeSize);
        const float InBlock = (InNode - std::floor(InNode)) * static_cast<float>(kProbesPerSide - 1);
        First[Axis] = std::min(static_cast<int32_t>(InBlock), kProbesPerSide - 2);
        Share[Axis] = InBlock - static_cast<float>(First[Axis]);
        First[Axis] += Block.m_Block[Axis] * kProbesPerSide;
    }

    float Sum = 0.0f;

    for (int32_t Corner = 0; Corner < 8; ++Corner)
    {
        const int32_t Far[3] = { Corner & 1, Corner >> 1 & 1, Corner >> 2 };
        const int32_t Texel = First[0] + Far[0] + kAtlasSize * (First[1] + Far[1] + kAtlasSize * (First[2] + Far[2]));
        const auto* Halves = reinterpret_cast<const __m128i*>(&Probes.GetAtlas(0)[static_cast<size_t>(Texel)]);
        float Weight = 1.0f;

        for (size_t Axis = 0; Axis < std::size(Share); ++Axis)
        {
            Weight *= Far[Axis] != 0 ? Share[Axis] : 1.0f - Share[Axis];
        }

        Sum += Weight * Enlighten::UnpackHalf4(_mm_loadl_epi64(Halves)).GetX();
    }

    return Sum;
}

static void TestProbeTextures(void)
{
    static constexpr double kTolerance = 0.1; // a half has steps of 1/16 at 100
    const EvenProbeSet Sets[] = { { { 0, 0, 0 }, true }, { { 1, 0, 0 }, false }, { { -3, 0, 2 }, true } };
    Enlighten::PppiManager Probes;

    const auto Add = [&Sets](Enlighten::PppiManager& Target)
    {
        for (const EvenProbeSet& Set : Sets)
        {
            CHECK(Target.AddProbeSet(Set.m_Core) == nullptr);
        }
    };

    const auto Update = [&Sets](Enlighten::PppiManager& Target, bool bIsNew)
    {
        for (const EvenProbeSet& Set : Sets)
        {
            Target.UpdateAtlas(Set.m_Core, Set.m_Light, bIsNew);
        }
    };

    // Every place of a set, in all windows, has the light that it should have.
    const auto CheckLight = [&Probes](const EvenProbeSet& Set, bool bIsThere)
    {
        const float* Origin = Set.m_Core.m_MetaData.m_Origin;

        for (const float X : { 0.5f, 7.75f, 8.25f, 15.0f, 16.5f, 31.5f })
        {
            for (int32_t Window = 0; Window < Enlighten::PppiManager::kWindowCount; ++Window)
            {
                const std::array<float, 3> Place = { Origin[0] + X, Origin[1] + 0.6f * X, Origin[2] + kSetSize - X };
                const std::optional<float> Light = SampleProbes(Probes, Window, Place);
                const bool bIsInside = std::ranges::all_of(Place, [Window](float Axis) { return std::abs(Axis) < (32 << Window); });

                // In the last window a set shows only as a part of the block above it, which its neighbours share.
                if (bIsInside && (bIsThere || Window < Enlighten::PppiManager::kWindowCount - 1))
                {
                    CHECK(Light.has_value() == bIsThere && (!bIsThere || IsNear(*Light, EvenProbeSet::GetLight(Place), kTolerance)));
                }
            }
        }
    };

    Add(Probes);
    CHECK(Probes.GetVoxelSize() == 1.0f && Probes.AddProbeSet(Sets[0].m_Core) != nullptr); // there already
    Probes.UpdateIndirection({ 1.0f, 2.0f, 3.0f });
    Update(Probes, true);

    for (const EvenProbeSet& Set : Sets)
    {
        CheckLight(Set, true);
    }

    // Nothing new, nothing changes.
    Probes.ForgetChanges();
    Probes.UpdateIndirection({ -4.0f, 5.0f, 6.0f });
    Update(Probes, false);
    CHECK(Probes.GetChangedAtlas().IsEmpty() && Probes.GetChangedWindows()[0].IsEmpty());

    // However the grids got to where they are, all places with probes show the same as in new ones.
    for (const std::array<float, 3> Center : { std::array{ 40.0f, 0.0f, 0.0f }, std::array{ -70.0f, 33.0f, 90.0f },
                                               std::array{ 5000.0f, 0.0f, 0.0f }, std::array{ -20.0f, -20.0f, 60.0f } })
    {
        const float Middle[] = { Center[0], Center[1], Center[2] };
        Enlighten::PppiManager Fresh;
        Add(Fresh);
        Fresh.UpdateIndirection(Middle);
        Probes.UpdateIndirection(Middle);

        const auto IsRight = [](const Enlighten::PppiManager::BlockReference& Moved, const Enlighten::PppiManager::BlockReference& New)
        { return New.m_NodeSize == 0 || (std::ranges::equal(Moved.m_Block, New.m_Block) && Moved.m_NodeSize == New.m_NodeSize); };
        CHECK(std::ranges::equal(Probes.GetIndirection(), Fresh.GetIndirection(), IsRight));
    }

    // One set goes, the others stay as they are.
    Enlighten::PppiManager Emptied;
    Add(Emptied);
    Emptied.UpdateIndirection({ 0.0f, 0.0f, 0.0f });
    Update(Emptied, true);
    Probes.UpdateIndirection({ 0.0f, 0.0f, 0.0f });
    Probes.RemoveProbeSet(Sets[2].m_Core);
    CHECK(Probes.GetProbeSetCount() == 2 && !Probes.HasProbeSet(Sets[2].m_Core));
    Probes.UpdateAtlas(Sets[0].m_Core, Sets[0].m_Light, true);
    Probes.UpdateAtlas(Sets[1].m_Core, Sets[1].m_Light, true);
    CheckLight(Sets[0], true);
    CheckLight(Sets[1], true);
    CheckLight(Sets[2], false);

    // When all are gone and come back, everything is as it was. In between a few places still name a block that two sets had in common.
    const std::vector<Enlighten::PppiManager::BlockReference> Before(Emptied.GetIndirection().begin(), Emptied.GetIndirection().end());

    for (const EvenProbeSet& Set : Sets)
    {
        Emptied.RemoveProbeSet(Set.m_Core);
    }

    CHECK(Emptied.GetVoxelSize() == 0.0f && Emptied.GetProbeSetCount() == 0);
    Add(Emptied);
    CHECK(std::ranges::equal(Emptied.GetIndirection(), Before, {}, &Enlighten::PppiManager::BlockReference::m_NodeSize,
                             &Enlighten::PppiManager::BlockReference::m_NodeSize));
    Probes.RemoveProbeSet(Sets[0].m_Core);
    Probes.RemoveProbeSet(Sets[1].m_Core);

    // Off the grid, or too far away.
    EvenProbeSet Wrong({ 0, 0, 0 }, false);
    Wrong.m_Core.m_MetaData.m_Origin[1] = 5.0f;
    CHECK(Probes.AddProbeSet(Wrong.m_Core) != nullptr);
    Wrong.m_Core.m_MetaData.m_Origin[1] = 4096.0f;
    CHECK(Probes.AddProbeSet(Wrong.m_Core) != nullptr && Probes.GetProbeSetCount() == 0);
}

/** @brief What a system without a lightmap gets back from the probes round it. */
static void TestProbeBounce(void)
{
    using Octant = Enlighten::ProbeVisibilityHeader::Octant;

    static constexpr double kTolerance = 1.0e-3;
    static constexpr float kFromX = 8.0f; // more light from +x, red only
    static constexpr float kSamples[][2][3] = {
        { { 3.0f, 5.0f, 6.0f }, { 1.0f, 0.0f, 0.0f } },    // in the finer part of the first set; faces +x
        { { 20.0f, 21.0f, 30.5f }, { -2.0f, 0.0f, 0.0f } }, // in the coarser one; the normal has not the length 1
        { { 50.0f, 9.0f, 1.0f }, { 0.0f, 1.0f, 0.0f } },   // in the second set
    };

    EvenProbeSet Sets[] = { { { 0, 0, 0 }, true }, { { 1, 0, 0 }, false } };
    std::vector<Enlighten::InterpolationInputSet> Inputs;

    for (EvenProbeSet& Set : Sets)
    {
        for (Enlighten::ProbeLight& Light : Set.m_Light)
        {
            Light.m_Coefficients[0][1] = kFromX;
            Light.m_Coefficients[2][0] = -1.0f; // less than nothing counts as nothing
        }

        Inputs.emplace_back(Set.m_Core, Set.m_Light);
        CHECK(Inputs.back().IsUsable());
    }

    Writer List;
    List.Add(Enlighten::ClusterListHeader{ static_cast<uint32_t>(std::size(kSamples)), {} });

    for (const auto& [Place, Normal] : kSamples)
    {
        List.Add(std::array{ Place[0], Place[1], Place[2], 1.0f, Normal[0], Normal[1], Normal[2], 0.0f });
    }

    Geo::AlignedBytes ListMemory(List.size());
    memcpy(ListMemory.data(), List.GetSpan().data(), List.size());
    Geo::AlignedBytes InputMemory(sizeof(Enlighten::InputWorkspaceHeader));
    auto* Input = reinterpret_cast<Enlighten::InputWorkspaceHeader*>(InputMemory.data());
    *Input = {};
    Input->m_Signature = Enlighten::kInputWorkspaceSignature;
    Input->m_ClusterCount = static_cast<int32_t>(std::size(kSamples));

    Enlighten::InputWorkspace System{};
    System.m_InputWorkspacePrecomp = { InputMemory.data(), static_cast<int32_t>(InputMemory.size()),
                                       Enlighten::RadDataType::InputWorkspace, 1 };
    CHECK(!Enlighten::ProbeBounceWorkspace::IsPossible(System));
    System.m_ClusterProbeSampleBounceData = { ListMemory.data(), static_cast<int32_t>(ListMemory.size()),
                                              Enlighten::RadDataType::InputUnknown23, 1 };
    CHECK(Enlighten::ProbeBounceWorkspace::IsPossible(System));

    static constexpr auto kPrecision = Enlighten::PrecisionHint::Full;
    Geo::AlignedBytes BounceMemory(Enlighten::IncidentLightingBuffer::GetSize(&System, kPrecision));
    auto* Bounce = Enlighten::IncidentLightingBuffer::Create(BounceMemory.data(), System, kPrecision);
    Enlighten::ProbeBounceWorkspace Workspace;

    const auto GetColour = [&System, &Inputs, &Workspace, Bounce](size_t Cluster)
    {
        Workspace.FindProbes(System, Inputs);
        Workspace.Update(System, Inputs, *Bounce);
        std::array<float, 4> Colour;
        _mm_storeu_ps(Colour.data(), Enlighten::LoadLightValue(Bounce->GetValues(), Cluster, kPrecision));

        return Colour;
    };

    static constexpr float kFacingX[] = { 1.0f, -1.0f, 0.0f };

    for (size_t Cluster = 0; Cluster < std::size(kSamples); ++Cluster)
    {
        const auto& Place = kSamples[Cluster][0];
        const std::array<float, 4> Colour = GetColour(Cluster);
        CHECK(IsNear(Colour[0], EvenProbeSet::GetLight({ Place[0], Place[1], Place[2] }) + kFacingX[Cluster] * kFromX, kTolerance));
        CHECK(Colour[1] == 0.0f && Colour[2] == 0.0f && Colour[3] == 0.0f);
    }

    // The last place is nearest to the corner at (48, 16, 0). When that sees only its neighbour along x, these two share the light.
    static constexpr float kCornerX = 48.0f;
    static constexpr float kCornerY = 16.0f;
    static constexpr float kPartSize = 16.0f;
    static constexpr int kOctant = 1; // from 48 to 64 in x, and the lower half in y and z
    static constexpr int kNearest = 2;
    static constexpr int kNeighbour = 3;
    static constexpr int kPairOfThese = 13; // behind the seven pairs with corner 0 and the six with corner 1

    Enlighten::ProbeVisibilityHeader::Node Seen{};
    std::ranges::fill(Seen.m_Octants, Octant{ Octant::kAllPairs, {} });
    Seen.m_Octants[kOctant].m_VisiblePairs = 1u << kPairOfThese;
    CHECK(Seen.m_Octants[kOctant].IsPairVisible(kNearest, kNeighbour) && !Seen.m_Octants[kOctant].IsPairVisible(0, kNearest));

    Writer Visibility;
    Visibility.Add(Enlighten::ProbeVisibilityHeader{ Enlighten::kProbeVisibilitySignature, Enlighten::kProbeSetVersion, 1 });
    Visibility.Add(Seen);
    Geo::AlignedBytes VisibilityMemory(Visibility.size());
    memcpy(VisibilityMemory.data(), Visibility.GetSpan().data(), Visibility.size());
    Sets[1].m_Core.m_VisibilityData_maybe = { VisibilityMemory.data(), static_cast<int32_t>(VisibilityMemory.size()),
                                              Enlighten::RadDataType::ProbeVisibility, 1 };

    const float Share = (kSamples[2][0][0] - kCornerX) / kPartSize;
    const float Expected = EvenProbeSet::GetLight({ kCornerX + Share * kPartSize, kCornerY, 0.0f });
    CHECK(IsNear(GetColour(2)[0], Expected, kTolerance));
}

static void TestWorker(void)
{
    static constexpr int kMostPasses = 50;
    static constexpr auto kNoLimit = std::chrono::hours(1);

    const Writer File = MakeSystemFile();
    Enlighten::CpuWorker Worker;
    Geo::GeoMemoryStream First(File.GetSpan());
    Geo::GeoMemoryStream Second(File.GetSpan());
    CHECK(Worker.AddSystem(First) == nullptr);
    CHECK(Worker.AddSystem(Second) != nullptr); // there already
    CHECK(Worker.GetSystemCount() == 1 && Worker.GetLightmapCount() == 1);

    const Writer ProbeFile = MakeProbeSetFile();
    Geo::GeoMemoryStream FirstProbes(ProbeFile.GetSpan());
    Geo::GeoMemoryStream SecondProbes(ProbeFile.GetSpan());
    CHECK(Worker.AddProbeSet(FirstProbes) == nullptr && Worker.AddProbeSet(SecondProbes) != nullptr);
    CHECK(Worker.GetProbeSetCount() == 1 && Worker.GetProbes(0).m_Light.size() == kProbes + kVirtualProbes);
    const auto GetSkyOfProbe = [&Worker](void) { return Worker.GetProbes(0).m_Light[0].m_Coefficients[0][0]; };

    const Enlighten::SolvedLightmap& Lightmap = Worker.GetLightmap(0);
    CHECK(Lightmap.m_SystemId == kSystemId && Lightmap.m_Width == kLightmapWidth && Lightmap.m_Height == kLightmapHeight);

    const auto Settle = [&Worker](void)
    {
        int Passes = 0;

        while (!Worker.Update(kNoLimit) && Passes < kMostPasses)
        {
            ++Passes;
        }

        return Passes;
    };

    const auto GetRed = [&Lightmap](void)
    { return Enlighten::UnpackHalf4(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(&Lightmap.m_Irradiance[0]))).GetX(); };

    // Without any light the first solve gives a black lightmap, and that was all.
    CHECK(Settle() < kMostPasses && GetRed() == 0.0f);

    // A sky of 1 everywhere: the lightmap takes the value of its whole from it.
    Worker.SetEnvironment(std::vector<Enlighten::Float4>(Enlighten::CpuWorker::kEnvironmentValueCount, Enlighten::Float4::Splat(1.0f)));
    CHECK(Settle() < kMostPasses && GetRed() > 0.0f);
    const float Red = GetRed();
    const uint32_t Version = Lightmap.m_Version;
    const uint32_t ProbeVersion = Worker.GetProbes(0).m_Version;
    CHECK(IsNear(GetSkyOfProbe(), 1.0, 1.0e-3)); // the first probe sees nothing but the sky

    // Nothing new: nothing is solved. A brighter sky is something new.
    CHECK(Worker.Update(kNoLimit) && Lightmap.m_Version == Version && Worker.GetProbes(0).m_Version == ProbeVersion);
    Worker.SetEnvironment(std::vector<Enlighten::Float4>(Enlighten::CpuWorker::kEnvironmentValueCount, Enlighten::Float4::Splat(2.0f)));
    CHECK(!Worker.Update(kNoLimit) && Lightmap.m_Version == Version + 1);
    CHECK(Settle() < kMostPasses && IsNear(GetRed(), 2.0 * Red, 1.0e-3 * Red));
    CHECK(IsNear(GetSkyOfProbe(), 2.0, 1.0e-3) && Worker.GetProbes(0).m_Version != ProbeVersion);

    // Without time a pass goes on where the last one stopped, and still comes to its end.
    Worker.RemoveEnvironment();
    int Steps = 0;

    while (!Worker.Update(Enlighten::CpuWorker::Clock::duration::zero()) && Steps < 10 * kMostPasses)
    {
        ++Steps;
    }

    CHECK(Steps > 1 && Steps < 10 * kMostPasses && GetRed() == 0.0f);

    Worker.RemoveAll();
    CHECK(Worker.GetSystemCount() == 0 && Worker.GetLightmapCount() == 0 && Worker.GetProbeSetCount() == 0 && Worker.Update(kNoLimit));
}

static void TestSunShadows(void)
{
    const Writer Data = MakeVisibility();
    Geo::AlignedBytes Memory(Data.size());
    memcpy(Memory.data(), Data.GetSpan().data(), Data.size());
    const auto& Header = *reinterpret_cast<const Enlighten::VisibilityHeader*>(Memory.data());
    CHECK(Enlighten::FindVisibilityFault(Memory.GetSpan()) == nullptr);
    CHECK(Enlighten::FindVisibilityFault(Header, 2) == nullptr);
    CHECK(Enlighten::FindVisibilityFault(Header, 5) != nullptr); // five clusters take two bytes

    // A workspace of two clusters: only their number is read.
    Geo::AlignedBytes InputMemory(sizeof(Enlighten::InputWorkspaceHeader));
    auto* Input = reinterpret_cast<Enlighten::InputWorkspaceHeader*>(InputMemory.data());
    *Input = {};
    Input->m_Signature = Enlighten::kInputWorkspaceSignature;
    Input->m_ClusterCount = 2;
    Enlighten::InputWorkspace Workspace{};
    Workspace.m_InputWorkspacePrecomp = { InputMemory.data(), static_cast<int32_t>(InputMemory.size()),
                                          Enlighten::RadDataType::InputWorkspace, 0 };
    Enlighten::PrecomputedVisibilityWorkspace Cache(Header, 2);

    const auto GetLit = [&Workspace, &Cache](float X, float Y, float Z)
    {
        std::array<uint8_t, 2> Lit{};
        const float Direction[4] = { X, Y, Z, 0.0f };
        CHECK(Enlighten::SetDirectionalVisibility(Workspace, Cache, Direction, Lit));

        return Lit;
    };

    // The places' bytes are 0F, 0F 0C 00 03, 00: the lower half of a byte is the first cluster with two bits, then the second.
    CHECK((GetLit(0.0f, -1.0f, 0.0f) == std::array<uint8_t, 2>{ 255, 255 })); // the sun straight above
    CHECK((GetLit(0.0f, 0.0f, 1.0f) == std::array<uint8_t, 2>{ 0, 255 }));    // from -z: a quarter of the way round
    CHECK((GetLit(0.0f, 0.0f, -1.0f) == std::array<uint8_t, 2>{ 255, 0 }));   // from +z: three quarters

    // And below. The direction is made to length 1 with an estimate, as in retail, so a trace of the ring above may be left.
    const auto Below = GetLit(0.0f, 1.0f, 0.0f);
    CHECK(Below[0] <= 1 && Below[1] <= 1);

    // Half way up between two of them, both count.
    const auto Between = GetLit(0.0f, -1.0f, 1.0f);
    CHECK(Between[1] == 255 && abs(Between[0] - 127) <= 1);

    // A packed block never writes past its target.
    uint8_t Target[2] = { 1, 1 };
    const uint8_t Packed[] = { 128 + 100, 7, 1, 9 };
    CHECK(Enlighten::UnpackVisibilityBlock(Packed, std::span<uint8_t>(Target).first(1)) == 101);
    CHECK(Target[0] == 7 && Target[1] == 1);
}

static void TestBounce(void)
{
    static constexpr auto kPrecision = Enlighten::PrecisionHint::Full;
    const Writer Block = MakeResampling();
    Geo::AlignedBytes Data(Block.size());
    memcpy(Data.data(), Block.GetSpan().data(), Block.size());
    const auto* Resampling = reinterpret_cast<const Enlighten::ResamplingHeader*>(Data.data());

    std::array<Enlighten::HalfColour, 8> Lightmap{};
    Lightmap[7] = { { 0x4000, 0, 0, 0 } }; // 2 at x 3, y 1, which is the second cluster's pixel
    Lightmap[0] = { { 0x3C00, 0, 0, 0 } }; // 1 for the first cluster

    Geo::AlignedBytes Memory(sizeof(Enlighten::IncidentLightingBuffer) + 2 * Enlighten::GetLightValueSize(kPrecision));
    auto* Bounce = reinterpret_cast<Enlighten::IncidentLightingBuffer*>(Memory.data());
    *Bounce = { kSystemId, 2, 0, 0, kPrecision };
    memset(Bounce->GetValues(), 0, 2 * Enlighten::GetLightValueSize(kPrecision));
    const auto GetRed = [Bounce](size_t Cluster) { return Enlighten::LoadLightValue(Bounce->GetValues(), Cluster, kPrecision).GetX(); };

    std::array<float, 3> History = { 0.5f, 0.0f, 0.0f }; // the group was not solved
    CHECK(Enlighten::DoResampleBounce({ Resampling, Lightmap.data(), 4, { History }, 2.0f, Bounce }));
    CHECK(GetRed(0) == 0.0f && GetRed(1) == 0.0f && History[0] == 0.5f);

    History[0] = -1.0f; // now it was
    CHECK(Enlighten::DoResampleBounce({ Resampling, Lightmap.data(), 4, { History }, 2.0f, Bounce }));
    CHECK(GetRed(0) == 0.5f && GetRed(1) == 1.0f && History[0] == 0.0f);

    Bounce->m_ClusterCount = 3;
    CHECK(!Enlighten::DoResampleBounce({ Resampling, Lightmap.data(), 4, { History }, 2.0f, Bounce }));
}

int main(void)
{
    TestGuid();
    TestStream();
    TestSystem();
    TestProbeSet();
    TestLayouts();
    TestDamage(MakeSystemFile(), LoadSystem, Enlighten::SystemDataBlock::Part_All);
    TestDamage(MakeProbeSetFile(), LoadProbes, Enlighten::ProbeSetPart_All);
    TestUvMap();
    TestAlbedoMap();
    TestHash();
    TestNumbers();
    TestLamps();
    TestFlatLight();
    TestInputSum();
    TestSky();
    TestLightmap();
    TestProbeLight();
    TestSunShadows();
    TestBounce();
    TestProbeTextures();
    TestProbeBounce();
    TestWorker();

    printf(s_Failures == 0 ? "all lighting checks passed\n" : "%d lighting checks failed\n", s_Failures);

    return s_Failures;
}
