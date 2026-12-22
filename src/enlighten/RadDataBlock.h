#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "enlighten/GeoGuid.h"

namespace Enlighten
{

/**
 * @brief What a data block holds: the number beside its length. The numbers are retail's: 0x14072ACA0, which turns the bytes of every
 * kind around for other machines, has a case for each (read). The names come from retail's error texts where it has one; "Unknown" says
 * it has none.
 */
enum class RadDataType : uint16_t
{
    None = 0,
    Radiosity = 1,             // RadSystemCore::m_RadiosityPrecomp
    InputWorkspace = 4,        // InputWorkspace::m_InputWorkspacePrecomp
    ProbeSet = 5,              // RadProbeSetCore::m_ProbeSetPrecomp, a list of its own for every probe
    ClusterMaterials = 6,      // ClusterAlbedoWorkspaceMaterialData::m_ClusterMaterials
    MaterialGuids = 8,         // ClusterAlbedoWorkspaceMaterialData::m_MaterialGuids
    ProjectedPoints = 15,      // InputWorkspace::m_ProjectedPointData; empty in all of the game's files
    OctreeInterpolation = 17,  // RadProbeSetCore::m_InterpolationData, probes in an octree
    RegularInterpolation = 18, // the same for a regular grid; not in the game's files
    ProbeVisibility = 20,      // RadProbeSetCore, block 3; the name is ours, from its use in probe interpolation (inferred)
    InputUnknown22 = 22,       // InputWorkspace, block 2: 16 bytes for each cluster
    InputUnknown23 = 23,       // InputWorkspace, block 3: 32 bytes for each cluster; the light of probes on a system needs it
    EntireProbeSet = 24,       // RadProbeSetCore::m_EntireProbeSetPrecomp, one list for a group of probes
    ProbeSetDebug = 26,        // RadProbeSetCore::m_ProbeSetDebugData
    Resampling = 27,           // RadSystemCore::m_ResamplingData
};

/**
 * @brief Where a block of precomputed data is, how long, and of which kind. A header holds several of them; in a file the address is
 * whatever it was when the file was made, and loading replaces it. Read in 0x1407953A0 and 0x14072ACA0.
 */
struct RadDataBlock
{
    void* m_Data;
    int32_t m_Length;
    RadDataType m_Type;
    uint16_t m_Version; // for a solver's lists: 0 for the plain code, 1 for the code with SSE (0x140762B40, read); all of the game's are 1

    template <typename T>
    const T* Get(void) const noexcept
    {
        return static_cast<const T*>(m_Data);
    }

    std::span<const uint8_t> GetBytes(void) const noexcept
    {
        return { static_cast<const uint8_t*>(m_Data), m_Data != nullptr && m_Length > 0 ? static_cast<size_t>(m_Length) : 0 };
    }
};

static_assert(sizeof(RadDataBlock) == 16);

// ---- the signatures ------------------------------------------------------------------------------------------------

inline constexpr uint32_t MakeSignature(const char (&Text)[5]) noexcept
{
    return static_cast<uint32_t>(static_cast<uint8_t>(Text[0])) | static_cast<uint32_t>(static_cast<uint8_t>(Text[1])) << 8 |
           static_cast<uint32_t>(static_cast<uint8_t>(Text[2])) << 16 | static_cast<uint32_t>(static_cast<uint8_t>(Text[3])) << 24;
}

inline constexpr uint32_t kRadiositySignature = MakeSignature("GESG");
inline constexpr uint32_t kInputWorkspaceSignature = MakeSignature("GEIW");
inline constexpr uint32_t kClusterTreeSignature = MakeSignature("GEDG");
inline constexpr uint32_t kProbeSetSignature = MakeSignature("GESH"); // both kinds of probe set
inline constexpr uint32_t kProbeOctreeSignature = MakeSignature("GEPO");
inline constexpr uint32_t kProbeVisibilitySignature = MakeSignature("GEPV");
inline constexpr uint32_t kProbeDebugSignature = MakeSignature("GEPD");
inline constexpr uint32_t kResamplingSignature = MakeSignature("GERD");
inline constexpr uint32_t kVisibilitySignature = MakeSignature("GEVS");

inline constexpr uint32_t kRadiosityVersion = 37;
inline constexpr uint32_t kProbeSetVersion = 40;
inline constexpr uint32_t kResamplingVersion = 2;
inline constexpr uint32_t kVisibilityVersion = 5;
inline constexpr uint32_t kClusterTreeVersion = 12;

// ---- what lies at the start of each kind ---------------------------------------------------------------------------
// The layouts are read from the functions that turn the bytes around, 0x140729A50 to 0x14072B5B0 and 0x1407357A0 to 0x140735990, and
// measured: every block of every file of the game ends where they say.

/** @brief How the light of the clusters of all systems in reach falls on a lightmap. Kind 1. Read in 0x140751FA0. */
struct RadiosityHeader
{
    /** @brief The lists of a group, one behind the other in memory. */
    struct GroupLists
    {
        const uint16_t* m_ClusterScales;    // for each cluster: what the weights of all pixels are multiplied by
        const uint32_t* m_Clusters;         // which one, among the values of its system; the systems follow each other
        const uint16_t* m_ClustersOfSystem; // how many of the clusters belong to each system
        const uint8_t* m_Directions;        // for each square, for each cluster: where its light comes from
        const uint8_t* m_Weights;           // for each pixel, half a byte for each cluster: the root of its weight
        const uint16_t* m_PixelX;           // the first pixels are one for each square
        const uint16_t* m_PixelY;
        const uint8_t (*m_Normals)[4];      // for each square: the normal of the surface, 0 for -1 and 255 for 1
    };

    /** @brief Pixels of the lightmap that are solved together: they share their list of clusters. */
    struct PixelGroup
    {
        uint16_t m_PixelCount;
        uint16_t m_QuadCount; // squares of 2 by 2 pixels whose own four bytes are stored here; the squares of all groups are all squares
        uint16_t m_CopiedPixelCount; // pixels that get the colour of another one; 0 in all files
        uint16_t m_CopiedQuadCount;  // squares that get the direction of another one; 0 in all files
        uint16_t m_ClusterCount;
        uint8_t m_WeightShift; // 1: half a byte for every pixel and cluster
        uint8_t m_Unknown0B;   // 0 in all files
        uint16_t m_SystemCount;
        uint16_t m_Unknown0E;  // 0 in all files
        int32_t m_DataOffset;  // from this record
        uint32_t m_Unknown14[3];

        /** @brief For a group without copied pixels. */
        GroupLists GetLists(void) const noexcept;
    };

    uint32_t m_Signature;
    uint32_t m_Version;
    int32_t m_GroupCount;
    int32_t m_SystemCount;
    uint16_t m_Width;
    uint16_t m_Height;
    uint16_t m_MaxPixelCount; // of a group
    uint16_t m_MaxQuadCount;
    uint32_t m_PixelCount; // that are used
    uint32_t m_QuadCount;

    std::span<const PixelGroup> GetGroups(void) const noexcept
    {
        return { reinterpret_cast<const PixelGroup*>(this + 1), static_cast<size_t>(m_GroupCount) };
    }

    /** @brief The systems whose clusters light this one, in the order their buffers have to be given in. The sky is the first. */
    std::span<const Geo::GeoGuid> GetSystems(void) const noexcept
    {
        return { reinterpret_cast<const Geo::GeoGuid*>(GetGroups().data() + m_GroupCount), static_cast<size_t>(m_SystemCount) };
    }

    /** @brief How many values the input lighting of each system has: its clusters and the nodes above them. */
    std::span<const int32_t> GetInputSizes(void) const noexcept
    {
        return { reinterpret_cast<const int32_t*>(GetSystems().data() + m_SystemCount), static_cast<size_t>(m_SystemCount) };
    }

    /** @brief The squares of 2 by 2 pixels, row by row. */
    uint32_t GetQuadsPerRow(void) const noexcept { return m_Width / 2u; }
    uint32_t GetQuadRows(void) const noexcept { return m_Height / 2u; }

    /** @brief For each square, which of the eight around it belong to the same surface; see DirectionNeighbour. */
    std::span<const uint8_t> GetNeighbours(void) const noexcept;
};

static_assert(sizeof(RadiosityHeader) == 32);
static_assert(sizeof(RadiosityHeader::PixelGroup) == 32);

/**
 * @brief The surface of a system, cut into clusters of samples. Kind 4. Four samples lie together in 16 bytes, a u32 for each: its first
 * three bytes are the place, from the lowest corner of the cluster's box (0) to the highest (255); the fourth bytes of the first three
 * samples are the normal that all four share, out of the surface, 0 for -1 and 254 for 1. Read in 0x14076BE80.
 */
struct InputWorkspaceHeader
{
    /** @brief The box around the samples, and for each axis the ends between which their normals lie, packed like the samples' own. */
    struct Bounds
    {
        float m_Min[3];
        uint32_t m_FirstNormal;
        float m_Max[3];
        uint32_t m_LastNormal;

        bool HasOneNormal(void) const noexcept { return m_FirstNormal == m_LastNormal; }
    };

    static constexpr uint32_t kClustersPerBlock = 32;

    float m_BoxMin[4]; // of the whole system; the fourth is 0
    float m_BoxMax[4];
    uint32_t m_Signature;
    int32_t m_SampleCount; // four times the last of the cluster starts: samples are kept in fours
    int32_t m_ClusterCount;
    int32_t m_NodeCount;           // of the tree, the clusters included: the length of the input lighting
    int32_t m_SampleOffset;        // u32 for each sample
    int32_t m_ClusterOffset;       // Bounds for each cluster
    int32_t m_BlockOffset;         // Bounds for each block of clusters
    int32_t m_ClusterStartsOffset; // u32 for each cluster and one more: its first sample, in fours
    int32_t m_TreeOffset;
    int32_t m_Unknown44;
};

static_assert(sizeof(InputWorkspaceHeader::Bounds) == 32);
static_assert(sizeof(InputWorkspaceHeader) == 0x48);

/** @brief The tree over the clusters, inside kind 4. Two bytes for every node follow; the first ones are the clusters' sizes. */
struct ClusterTreeHeader
{
    uint32_t m_Signature;
    uint32_t m_Version;
    int32_t m_ClusterCount;
    int32_t m_InnerNodeCount;
};

static_assert(sizeof(ClusterTreeHeader) == 16);

/**
 * @brief Which material each sample of a cluster has, and where its colour lies. Kind 6. Offsets count from the header. Read in
 * 0x140725FA0 and 0x140726440.
 */
struct ClusterMaterialsHeader
{
    /** @brief A material of a cluster. Its samples follow those of the material before it. */
    struct Part
    {
        uint16_t m_Weight; // of its samples together
        uint16_t m_Material;
    };

    struct Texel
    {
        uint16_t m_X;
        uint16_t m_Y;
    };

    uint32_t m_Size;
    uint32_t m_KeyCount;
    uint32_t m_ClusterCount;
    uint32_t m_SampleCount;
    uint32_t m_KeyOffset;     // u64 each
    uint32_t m_CountOffset;   // u16 for each cluster: how many parts it has
    uint32_t m_PartOffset;    // Part, as many as all counts together
    uint32_t m_TexelOffset;   // Texel for each sample, in the lightmap's size
    uint32_t m_WeightOffset;  // u16 for each sample
};

static_assert(sizeof(ClusterMaterialsHeader) == 36);

/** @brief The meshes of a system and what they are made of. Kind 8. Offsets count from the header. */
struct MaterialGuidsHeader
{
    /** @brief A mesh of the level. */
    struct Instance
    {
        Geo::GeoGuid m_Id; // the same as in the system's .uvlmap (measured, all 364 systems)
        uint32_t m_Unknown10;
        uint16_t m_Unknown14;
        uint16_t m_Unknown16;
    };

    struct Range
    {
        uint32_t m_Count;
        uint32_t m_First;
    };

    uint32_t m_Size;
    uint32_t m_InstanceCount;
    uint32_t m_InstanceOffset;
    uint32_t m_RangeCount;
    uint32_t m_RangeOffset;
    uint32_t m_GeometryCount;
    uint32_t m_GeometryOffset; // 32 bytes each
    uint32_t m_MaterialCount;
    uint32_t m_MaterialOffset; // 24 bytes each
};

static_assert(sizeof(MaterialGuidsHeader) == 36);
static_assert(sizeof(MaterialGuidsHeader::Instance) == 24);

/** @brief A list of 16 or 32 bytes for each cluster. Kinds 22 and 23. */
struct ClusterListHeader
{
    uint32_t m_Count;
    uint32_t m_Unknown04[3];
};

static_assert(sizeof(ClusterListHeader) == 16);

/** @brief How light falls on every probe by itself. Kind 5: the game's files have it, the game leaves it out. */
struct ProbeSetHeader
{
    struct Probe
    {
        uint16_t m_ClusterCount;
        uint8_t m_CoefficientCount; // 4: spherical harmonics of the first order
        uint8_t m_Unknown03;
        uint16_t m_SystemCount;
        uint16_t m_Culled; // 0xFFFF: no light reaches it; IsProbeCulled, 0x140766FF0 (read)
        float m_Unknown08;
        uint32_t m_DataOffset; // from this record
    };

    uint32_t m_Signature;
    uint32_t m_Version;
    int32_t m_ProbeCount;
    uint16_t m_SystemCount;
    uint16_t m_Unknown0E;
};

static_assert(sizeof(ProbeSetHeader) == 16);
static_assert(sizeof(ProbeSetHeader::Probe) == 16);

/** @brief How light falls on the probes, a group of near ones at a time. Kind 24. */
struct EntireProbeSetHeader
{
    /** @brief The lists of a group, one behind the other in memory. */
    struct GroupLists
    {
        const uint16_t* m_ClusterScales;    // for each cluster: what the weights of all probes are multiplied by
        const uint32_t* m_Clusters;         // which one, among the values of its system; the systems follow each other
        const uint16_t* m_ClustersOfSystem; // how many of the clusters belong to each system
        const uint8_t* m_Weights;           // for each probe, half a byte for each cluster: the root of its weight
        const uint8_t* m_Directions;        // for each probe, for each cluster: where its light comes from
        const int32_t* m_Probes;            // which probe
    };

    struct ProbeGroup
    {
        uint16_t m_ProbeCount;
        uint16_t m_ClusterCount;
        uint16_t m_SystemCount;
        uint8_t m_Unknown06; // 1 to 6
        uint8_t m_Unknown07; // no larger than the one before
        int32_t m_DataOffset; // from this record
        uint32_t m_Unknown0C; // 0 in all files

        /** @brief Read in 0x1407337B0. */
        GroupLists GetLists(void) const noexcept;
    };

    uint32_t m_Signature;
    uint32_t m_Version;
    int32_t m_GroupCount;
    int32_t m_SystemCount;

    std::span<const ProbeGroup> GetGroups(void) const noexcept
    {
        return { reinterpret_cast<const ProbeGroup*>(this + 1), static_cast<size_t>(m_GroupCount) };
    }

    std::span<const Geo::GeoGuid> GetSystems(void) const noexcept
    {
        return { reinterpret_cast<const Geo::GeoGuid*>(GetGroups().data() + m_GroupCount), static_cast<size_t>(m_SystemCount) };
    }

    std::span<const int32_t> GetInputSizes(void) const noexcept
    {
        return { reinterpret_cast<const int32_t*>(GetSystems().data() + m_SystemCount), static_cast<size_t>(m_SystemCount) };
    }
};

static_assert(sizeof(EntireProbeSetHeader) == 16);
static_assert(sizeof(EntireProbeSetHeader::ProbeGroup) == 16);

/** @brief Where the probes of a set are. Kind 17. */
struct ProbeOctreeHeader
{
    static constexpr size_t kMaxLevels = 7;
    static constexpr size_t kProbesPerNode = 27; // 3 by 3 by 3, the corners of its eight parts
    static constexpr size_t kChildrenPerNode = 8;
    static constexpr size_t kRootCorners[] = { 0, 1, 3, 4, 9, 10, 12, 13 }; // of the probes of a set without nodes; the rest is not used

    struct Node
    {
        static constexpr uint16_t kNoChild = 0xFFFF;

        uint32_t m_Probes[kProbesPerNode]; // all bits set where there is none; the virtual ones count on behind the others
        uint32_t m_PartLevels; // half a byte for each of its eight parts: 0 is the finest, 15 has no meaning of its own (0x1407370E0, read)
        uint16_t m_Children[kChildrenPerNode]; // how many nodes further on each is
    };

    /** @brief The two that a virtual probe lies between: probes, or virtual ones before it. */
    struct VirtualProbe
    {
        int32_t m_First;
        int32_t m_Second;
    };

    uint32_t m_Signature;
    uint32_t m_Version;
    uint16_t m_NodeCount;         // 0: only the 27 probes of the root follow
    uint16_t m_EnvironmentValues; // for each probe: how much of the sky it sees
    int32_t m_ProbeCount;
    int32_t m_ProbesOfLevel[kMaxLevels];
    int32_t m_VirtualProbeCount; // probes between two others, worked out from them after the solve
    int32_t m_VirtualProbesOfLevel[kMaxLevels];

    /** @brief The first one is as large as the set. 0x140737D60 (read). */
    std::span<const Node> GetNodes(void) const noexcept;

    /** @brief The probes of a set without nodes: see kRootCorners. Null for others. 0x140737F40 (read). */
    const uint32_t* GetRootProbes(void) const noexcept;

    /** @brief Those between two others, with the two that each is made from. 0x140738020 (read). */
    std::span<const VirtualProbe> GetVirtualProbes(void) const noexcept;
};

static_assert(sizeof(ProbeOctreeHeader) == 76);
static_assert(sizeof(ProbeOctreeHeader::Node) == 128);

/** @brief Which corners of a part of an octree see each other. Kind 20. In 0x140765140 (read). */
struct ProbeVisibilityHeader
{
    struct Octant
    {
        static constexpr uint32_t kAllPairs = 0x0FFFFFFF;

        uint32_t m_VisiblePairs; // a bit for each pair of corners: 0 and 1, 0 and 2, and so on to 6 and 7
        uint8_t m_Reach[8];      // round each corner, where nothing hides it: 255 is the longest way in the part

        /** @param First less than Second. */
        bool IsPairVisible(int First, int Second) const noexcept
        {
            static constexpr int kFirstBits[] = { 0, 7, 13, 18, 22, 25, 27 }; // 0x140CCD720

            return (m_VisiblePairs >> (kFirstBits[First] + Second - First - 1) & 1) != 0;
        }
    };

    struct Node
    {
        Octant m_Octants[8];
    };

    uint32_t m_Signature;
    uint32_t m_Version;
    int32_t m_NodeCount;

    std::span<const Node> GetNodes(void) const noexcept
    {
        return { reinterpret_cast<const Node*>(this + 1), static_cast<size_t>(m_NodeCount) };
    }
};

static_assert(sizeof(ProbeVisibilityHeader) == 12);
static_assert(sizeof(ProbeVisibilityHeader::Node) == 96);

/** @brief A signature, a version and how many records follow. Kinds 20, see above, and 26 (a float for each probe). */
struct ProbeListHeader
{
    uint32_t m_Signature;
    uint32_t m_Version;
    int32_t m_Count;
};

static_assert(sizeof(ProbeListHeader) == 12);

/**
 * @brief How the solved lightmap goes back onto the clusters, for the next bounce. Kind 27. Behind the header, each list on a multiple of
 * 16: how many weighted pixels each cluster has (u16), those pixels, a single pixel for each cluster, and the starts. Read in 0x1407603E0
 * and 0x14075E8D0.
 */
struct ResamplingHeader
{
    /** @brief One of the pixels that a cluster lies under. The game does not read these: its setting takes the single ones. */
    struct WeightedPixel
    {
        uint16_t m_X;
        uint16_t m_Y;
        float m_Weight;
    };

    /** @brief The pixel that stands for a cluster. */
    struct SinglePixel
    {
        uint16_t m_X;
        uint16_t m_Y;
        uint32_t m_Cluster;
    };

    uint32_t m_Signature;
    uint32_t m_Version;
    int32_t m_ClusterCount;
    int32_t m_StartCount; // the groups of pixels of the lightmap and one more
    int32_t m_WeightedPixelCount;
    uint32_t m_Unknown14[3];

    /** @brief One for each cluster, sorted by the group of pixels that it is in. */
    std::span<const SinglePixel> GetSinglePixels(void) const noexcept;

    /** @brief For each group of pixels its first single pixel, and at the end their number. */
    std::span<const uint32_t> GetStarts(void) const noexcept;
};

static_assert(sizeof(ResamplingHeader) == 32);

/**
 * @brief How much of each cluster the sun reaches, for 875 places of the sun. Has no block of its own; the text of retail calls it
 * PrecomputedVisibilityData. The places lie on rings around the vertical, from straight up to straight down. Four neighbouring ones make a
 * block, which is packed: a byte below 128 says how many bytes follow as they are, any other how often, less 128, the next one is meant.
 * Read in 0x140760B20, 0x140760190 and 0x14075F4F0.
 */
struct VisibilityHeader
{
    static constexpr size_t kMaxRings = 128;

    uint32_t m_Signature;
    uint32_t m_Version;
    Geo::GeoGuid m_SystemId;
    uint32_t m_Unknown18;       // 27 in all files
    int32_t m_ClustersPerByte;  // 4 in all files: two bits each, 0 for none of the cluster and 3 for all
    int32_t m_PlaceCount;       // of the sun, filled up to whole blocks
    int32_t m_BlockTableOffset; // u32 for each block: where it starts, from m_BlockOffset
    uint32_t m_BlockSize;       // of all blocks together
    uint32_t m_BlockOffset;     // 1452 in all files
    int32_t m_BlockCount;
    int32_t m_PlacesPerBlock; // 4 in all files
    int32_t m_RingCount;
    int32_t m_UsedPlaceCount;
    uint16_t m_FirstOfRing[kMaxRings];
    uint16_t m_CountOfRing[kMaxRings];

    /** @brief 0x14075FF30 (read). */
    uint32_t GetSize(void) const noexcept { return m_BlockSize + m_BlockOffset; }

    /** @brief The packed bytes of a block. */
    std::span<const uint8_t> GetBlock(int32_t Index) const noexcept;

    /** @brief The bytes that a place takes when it is unpacked. */
    size_t GetPlaceSize(int32_t ClusterCount) const noexcept
    {
        return (static_cast<size_t>(ClusterCount) + static_cast<size_t>(m_ClustersPerByte) - 1) / static_cast<size_t>(m_ClustersPerByte);
    }
};

static_assert(offsetof(VisibilityHeader, m_FirstOfRing) == 0x40);
static_assert(sizeof(VisibilityHeader) == 576);

/**
 * @brief Holds a block against its kind's layout, to the last byte. Ours: retail compares signature and version and trusts the rest.
 * @return null, or what is wrong.
 */
const char* FindFault(RadDataType Type, std::span<const uint8_t> Block) noexcept;

/** @brief The same for the header of the visibility data. */
const char* FindVisibilityFault(std::span<const uint8_t> Block) noexcept;

/** @brief And for its blocks: each has to unpack to the right size, and the rings have to lie within the places. */
const char* FindVisibilityFault(const VisibilityHeader& Visibility, int32_t ClusterCount) noexcept;

/** @brief Unpacks a block of visibility data. Inside 0x14075F4F0 (read). @return how many bytes came out; none are written past Target. */
size_t UnpackVisibilityBlock(std::span<const uint8_t> Packed, std::span<uint8_t> Target) noexcept;

} // namespace Enlighten
