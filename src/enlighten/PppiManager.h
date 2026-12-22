#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "enlighten/MaterialBuffers.h"
#include "enlighten/ProbeSolver.h"
#include "enlighten/RadProbeSetCore.h"

namespace Enlighten
{

/** @brief A place in a grid. */
struct GridPoint
{
    int32_t m_X = 0;
    int32_t m_Y = 0;
    int32_t m_Z = 0;

    friend constexpr auto operator<=>(const GridPoint&, const GridPoint&) = default;

    friend constexpr GridPoint operator+(const GridPoint& Left, const GridPoint& Right) noexcept
    {
        return { Left.m_X + Right.m_X, Left.m_Y + Right.m_Y, Left.m_Z + Right.m_Z };
    }

    friend constexpr GridPoint operator*(const GridPoint& Left, int32_t Right) noexcept
    {
        return { Left.m_X * Right, Left.m_Y * Right, Left.m_Z * Right };
    }
};

/** @brief A box in a grid, without what lies at its end. */
struct GridBox
{
    static constexpr int32_t kNothing = std::numeric_limits<int32_t>::max();

    GridPoint m_Min = { kNothing, kNothing, kNothing };
    GridPoint m_Max;

    bool IsEmpty(void) const noexcept { return m_Min.m_X >= m_Max.m_X || m_Min.m_Y >= m_Max.m_Y || m_Min.m_Z >= m_Max.m_Z; }
    void Add(const GridBox& Other) noexcept;
    bool Overlaps(const GridBox& Other) const noexcept;
};

/**
 * @brief Puts the light of the probes into textures, from which every pixel takes its own. The class name is retail's (an error text and
 * the source file it names); PPPI is its "per-pixel probe interpolation".
 *
 * A probe set is an octree. Each of its nodes has 3 by 3 by 3 probes, and these get a block of as many texels in the atlas, so that the
 * texture unit can blend between them. The indirection texture says for each place near the camera in which block it lies: seven grids of
 * 64 by 64 by 64 round the camera, one behind the other, each twice as wide as the one before. A grid does not move with the camera;
 * places that leave it on one side make room for those that come in on the other.
 *
 * Lengths are counted in voxels, 32 to a probe set's edge; all sets have to have the same.
 */
class PppiManager
{
public:
    static constexpr int32_t kAtlasSize = 96;  // 0x14072D2E0 (read)
    static constexpr int32_t kWindowSize = 64; // 0x14072D250 (read)
    static constexpr int32_t kWindowCount = 7;
    static constexpr size_t kColourCount = ProbeLight::kColourCount;

    /** @brief A texel of the indirection texture. */
    struct BlockReference
    {
        uint8_t m_Block[3] = {}; // counted in blocks
        uint8_t m_NodeSize = 0;  // in voxels, 2 to 64; 0 where there are no probes
    };

    PppiManager(void);
    ~PppiManager(void);

    PppiManager(const PppiManager&) = delete;
    PppiManager& operator=(const PppiManager&) = delete;

    /**
     * @brief Takes a set of probes; it has to stay where it is until RemoveProbeSet. 0x140792D60 with 0x140727910 and 0x140728900 (read).
     * @return null, or why it is left out.
     */
    const char* AddProbeSet(const RadProbeSetCore& ProbeSet);

    /**
     * @brief 0x140793330 with 0x14072E4F0 (read). As in retail, the place of the set may go on naming the block of the node above it, which
     * other sets have in common with it, even after these are gone, too. Nothing lies there then that would ask for light.
     */
    void RemoveProbeSet(const RadProbeSetCore& ProbeSet);

    /** @brief 0x140793080 (read). */
    bool HasProbeSet(const RadProbeSetCore& ProbeSet) const noexcept { return m_ProbeSets.contains(&ProbeSet); }
    size_t GetProbeSetCount(void) const noexcept { return m_ProbeSets.size(); }

    /** @brief Moves the grids to a place in the world, in steps of 32 voxels. 0x140793550 with 0x14072F6C0 (read). */
    void UpdateIndirection(const float (&Center)[3]);

    /**
     * @brief Writes the light of a set into the atlas, if it is new. 0x140793580 with 0x14072F540 and 0x1407305E0 (read). To be called for
     * every set after some were added or removed, even without new light: the texels at the borders are shared out then.
     * @param Light of the probes and the virtual ones behind them.
     */
    void UpdateAtlas(const RadProbeSetCore& ProbeSet, std::span<const ProbeLight> Light, bool bIsNew);

    /** @brief Metres; 0 without a set. 0x140793070 (read). */
    float GetVoxelSize(void) const noexcept { return m_VoxelSize; }

    /** @brief The middle of the grids. 0x140793050 (read). */
    const GridPoint& GetCenter(void) const noexcept { return m_Center; }

    /** @brief The atlas of a colour: x, then y, then z. A half for the light as a whole and one each for x, y and z. */
    std::span<const HalfColour> GetAtlas(size_t Colour) const noexcept { return m_Atlas[Colour]; }

    /** @brief The grids, one behind the other. */
    std::span<const BlockReference> GetIndirection(void) const noexcept { return m_Indirection; }

    /** @brief What has changed since ForgetChanges. */
    const GridBox& GetChangedAtlas(void) const noexcept { return m_ChangedAtlas; }

    /** @brief A box for each grid, in the texture. */
    std::span<const GridBox> GetChangedWindows(void) const noexcept { return m_ChangedWindows; }
    void ForgetChanges(void) noexcept; // 0x140792EC0 (read)

private:
    static constexpr int32_t kProbeSetLevels = 7;
    static constexpr int32_t kProbeSetSize = 1 << (kProbeSetLevels - 2); // voxels: 32
    static constexpr int32_t kRootSize = 1024;                          // voxels of one of the trees below
    static constexpr int32_t kRootsPerAxis = 8;
    static constexpr int32_t kRootOffset = kRootSize * kRootsPerAxis / 2;
    static constexpr int32_t kBlockSize = 3; // texels
    static constexpr int32_t kBlocksPerAxis = kAtlasSize / kBlockSize;
    static constexpr int32_t kBlockCount = kBlocksPerAxis * kBlocksPerAxis * kBlocksPerAxis;
    static constexpr uint16_t kNoProbe = 0xFFFF;

    using ProbeNode = ProbeOctreeHeader::Node;
    using ProbeMap = std::array<uint16_t, ProbeOctreeHeader::kProbesPerNode>; // for each texel of a block one of a set's m_Probes

    struct Cell
    {
        GridPoint m_Origin;
        int32_t m_Size = 0;

        Cell GetChild(size_t Child) const noexcept;
        GridBox GetBox(void) const noexcept;
    };

    /** @brief A node of the trees that hold all probe sets. 88 bytes in retail. */
    struct Node
    {
        uint16_t m_ReferenceCount = 0; // sets in it and paths through it
        uint16_t m_UserCount = 0;      // sets with probes in its block
        GridPoint m_Block;             // its first texel; the empty block when it has none
        std::array<std::unique_ptr<Node>, ProbeOctreeHeader::kChildrenPerNode> m_Children;
    };

    struct Texel
    {
        GridPoint m_Place;
        int32_t m_Level = 0;
    };

    struct PlacedProbe;
    using ProbesAtPlace = std::vector<PlacedProbe*>; // of all sets; the most detailed first, then the older

    /** @brief A probe at one place, and all texels that show it. 48 bytes in retail. */
    struct PlacedProbe
    {
        uint64_t m_PlaceKey = 0; // the same for the same place, in all sets
        uint16_t m_Level = 0;    // of the smallest node it is in
        bool m_bIsVirtual = false;
        uint16_t m_Probe = 0; // of its set
        std::vector<Texel> m_Texels;
        ProbesAtPlace* m_pAtSamePlace = nullptr; // this one and those of other sets, in m_Places
    };

    using PlaceAndLevel = std::pair<GridPoint, int32_t>;

    /** @brief A set as the textures need it. PppiCompiledProbeSet in retail's error texts, 344 bytes. */
    struct CompiledProbeSet
    {
        const RadProbeSetCore* m_ProbeSet = nullptr;
        const ProbeNode* m_Nodes = nullptr; // null: only the eight corners
        Cell m_Cell;
        uint32_t m_Age = 0; // greater for a newer one
        std::vector<ProbeMap> m_NodeMaps;
        ProbeMap m_CornerMap = {};
        std::vector<PlacedProbe> m_Probes;
        std::vector<PlacedProbe*> m_ProbesByPlace;
        std::map<PlaceAndLevel, uint16_t> m_Holes; // places in the set's blocks that have no probe, and the nearest one in the block

        Node* m_Parent = nullptr; // of the set's own node
        size_t m_ChildOfParent = 0;

        struct AtlasTexel
        {
            uint32_t m_Index;
            uint16_t m_Probe;
        };

        std::vector<AtlasTexel> m_AtlasTexels; // that get their light from this set
        bool m_bHasTexels = false;
        bool m_bIsWritten = false;
        GridBox m_AtlasBox;

    };

    class Compiler;

    // The atlas.
    GridPoint AllocateBlock(void);
    void FreeBlock(const GridPoint& Block);
    void ClearBlock(const GridPoint& Block);
    bool HasFreeBlock(void) const noexcept { return !m_FreeBlocks.empty() || m_NextBlock < kBlockCount; }
    void ClaimTexel(CompiledProbeSet& Set, uint16_t Probe, const Texel& Place);
    void ShareOutTexels(CompiledProbeSet& Set);
    void FillHole(const GridPoint& Place, const Texel& Target);
    void FillHoles(void);
    void FillHoles(CompiledProbeSet& Set, const ProbeNode& Source, const Node& Target, const Cell& Place, int32_t Level);
    void FillHoles(const ProbeMap& Map, const GridPoint& Block, const Cell& Place, int32_t Level, int32_t Width);

    // The trees.
    std::unique_ptr<Node>& GetRoot(const Cell& Place) noexcept;
    static size_t GetPartWith(const Cell& Place, int32_t Half) noexcept;
    Node& UseNode(std::unique_ptr<Node>& Slot, bool bHasBlock);
    void ReleaseNode(std::unique_ptr<Node>& Slot);
    void AddNodes(CompiledProbeSet& Set, const ProbeNode& Source, std::unique_ptr<Node>& Target, int32_t Level);
    void RemoveNodes(CompiledProbeSet& Set, const ProbeNode& Source, std::unique_ptr<Node>& Target);
    void PlaceProbes(CompiledProbeSet& Set);
    void InsertByPlace(CompiledProbeSet& Set);

    // The indirection.
    struct WindowTarget
    {
        int32_t m_First;
        int32_t m_End;
        std::array<GridPoint, kWindowCount> m_Origins;
    };

    static bool IsInWindow(const GridPoint& Center, const Cell& Place, int32_t Window) noexcept;
    void FillWindow(const GridBox& Box, int32_t Window, const GridPoint& Center, bool bClear);
    void WriteTree(const Node* Parent, const Node* Self, const Cell& Place, const GridBox& Box, int32_t Window, const GridPoint& Center,
                   bool bClear);
    void WriteProbeSet(const Node* Parent, const Node* Self, const Cell& Place, int32_t Window, const GridPoint& Center, bool bClear);
    void WriteNode(const Node& Self, const Cell& Place, const WindowTarget& Target);
    void WriteCube(const GridPoint& Origin, int32_t Size, const BlockReference& Value);
    static BlockReference MakeReference(const Node& Self, int32_t Size) noexcept;

    float m_VoxelSize = 0.0f;
    GridPoint m_Center;
    bool m_bHasCenter = false;

    std::array<std::unique_ptr<Node>, kRootsPerAxis * kRootsPerAxis * kRootsPerAxis> m_Roots;
    std::map<const RadProbeSetCore*, std::unique_ptr<CompiledProbeSet>> m_ProbeSets;
    std::list<CompiledProbeSet*> m_Newest;                         // all sets, the last one first
    std::map<GridPoint, std::vector<CompiledProbeSet*>> m_SetsAt; // by their corner
    std::map<uint64_t, ProbesAtPlace> m_Places;                   // by PlacedProbe::m_PlaceKey
    uint32_t m_NextAge = 0;
    bool m_bHasToFillHoles = true;

    std::vector<int32_t> m_FreeBlocks; // those given back; the last one goes out first
    int32_t m_NextBlock = 0;
    bool m_bHasEmptyBlock = false;
    GridPoint m_EmptyBlock;

    std::array<std::vector<HalfColour>, kColourCount> m_Atlas;
    std::vector<BlockReference> m_Indirection;
    std::vector<bool> m_IsTexelTaken;
    GridBox m_ChangedAtlas;
    std::array<GridBox, kWindowCount> m_ChangedWindows;
};

static_assert(sizeof(PppiManager::BlockReference) == 4);

} // namespace Enlighten
