#include "enlighten/PppiManager.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <utility>

#include "enlighten/Vec128.h"

namespace Enlighten
{

/** @brief One after the other. */
static constexpr int32_t GridPoint::* kAxes[] = { &GridPoint::m_X, &GridPoint::m_Y, &GridPoint::m_Z };

static constexpr size_t kBlockTexels = ProbeOctreeHeader::kProbesPerNode;

/** @brief Calls Function with every place of a cube and its number in a block, x first. */
template <typename Function>
static void ForEachPlace(int32_t Width, Function Visit)
{
    for (int32_t Z = 0; Z < Width; ++Z)
    {
        for (int32_t Y = 0; Y < Width; ++Y)
        {
            for (int32_t X = 0; X < Width; ++X)
            {
                static constexpr int32_t kRow = 3;
                Visit(GridPoint{ X, Y, Z }, static_cast<size_t>(X + kRow * (Y + kRow * Z)));
            }
        }
    }
}

/** @brief Which of the eight parts of a node a child is: 0 or 1 on each axis. */
static constexpr GridPoint GetPart(size_t Child) noexcept
{
    return { static_cast<int32_t>(Child & 1), static_cast<int32_t>(Child >> 1 & 1), static_cast<int32_t>(Child >> 2 & 1) };
}

/** @brief The number of a place in a grid that is Width wide and high, x first. */
static constexpr size_t GetIndex(const GridPoint& Place, int32_t Width) noexcept
{
    return static_cast<size_t>(Place.m_X + Width * (Place.m_Y + Width * Place.m_Z));
}

// ---- boxes ---------------------------------------------------------------------------------------------------------

void GridBox::Add(const GridBox& Other) noexcept
{
    for (const auto Axis : kAxes)
    {
        m_Min.*Axis = std::min(m_Min.*Axis, Other.m_Min.*Axis);
        m_Max.*Axis = std::max(m_Max.*Axis, Other.m_Max.*Axis);
    }
}

bool GridBox::Overlaps(const GridBox& Other) const noexcept
{
    return std::ranges::all_of(kAxes, [this, &Other](const auto Axis)
                               { return m_Min.*Axis < Other.m_Max.*Axis && Other.m_Min.*Axis < m_Max.*Axis; });
}

PppiManager::Cell PppiManager::Cell::GetChild(size_t Child) const noexcept
{
    const int32_t Half = m_Size / 2;

    return { m_Origin + GetPart(Child) * Half, Half };
}

GridBox PppiManager::Cell::GetBox(void) const noexcept
{
    return { m_Origin, m_Origin + GridPoint{ m_Size, m_Size, m_Size } };
}

// ---- a probe set as the textures need it ---------------------------------------------------------------------------

/** @brief Finds out where each probe of a set is, and which places of its blocks have none. 0x14072A1F0 (read). */
class PppiManager::Compiler
{
public:
    explicit Compiler(CompiledProbeSet& Set)
        : m_Set(Set), m_ProbeCount(static_cast<uint32_t>(Set.m_ProbeSet->m_MetaData.m_NumProbes)),
          m_Places(static_cast<size_t>(Set.m_ProbeSet->m_MetaData.m_NumProbesOutput))
    {
    }

    /** @return false when it has more probes than can be numbered. */
    bool Run(void);

private:
    /** @brief A probe at one place. */
    struct PlaceOfProbe
    {
        uint64_t m_Key = 0; // 0: the probe is in no node
        uint16_t m_Level = 0;
        uint16_t m_Probe = 0;
        size_t m_UseCount = 0;
    };

    static uint64_t MakeKey(const GridPoint& Place) noexcept;
    static uint16_t FindNearest(const ProbeMap& Map, const GridPoint& Hole, int32_t Width) noexcept;

    uint16_t AddProbe(uint32_t Probe, const GridPoint& Place, int32_t Level);
    void AddBlock(const uint32_t* Probes, const Cell& Place, int32_t Level, int32_t Width, ProbeMap& Map);
    void AddNode(const ProbeNode& Source, const Cell& Place, int32_t Level);

    CompiledProbeSet& m_Set;
    uint32_t m_ProbeCount;
    std::vector<PlaceOfProbe> m_Places; // one for each probe, and behind them those that a probe has besides its first
};

/** @brief In the order of these numbers, what lies on a coarser grid comes first. In 0x14072A550 (read). */
uint64_t PppiManager::Compiler::MakeKey(const GridPoint& Place) noexcept
{
    static constexpr int kBitsPerPart = 16;
    const auto Fineness = static_cast<uint16_t>(~std::countr_zero(static_cast<uint32_t>(Place.m_X | Place.m_Y | Place.m_Z)));
    uint64_t Key = Fineness;

    for (const int32_t Part : { Place.m_X, Place.m_Y, Place.m_Z })
    {
        Key = Key << kBitsPerPart | static_cast<uint16_t>(Part);
    }

    return Key;
}

/** @brief 0x14072DE00 (read). @return where it is in m_Places. */
uint16_t PppiManager::Compiler::AddProbe(uint32_t Probe, const GridPoint& Place, int32_t Level)
{
    const uint64_t Key = MakeKey(Place);
    const auto Others = m_Places.begin() + m_Set.m_ProbeSet->m_MetaData.m_NumProbesOutput;
    auto Found = m_Places.begin() + Probe;

    if (Found->m_Key != 0 && Found->m_Key != Key)
    {
        Found = std::find_if(Others, m_Places.end(), [Key](const PlaceOfProbe& Other) { return Other.m_Key == Key; });
    }

    if (Found == m_Places.end())
    {
        Found = m_Places.insert(Found, PlaceOfProbe());
    }

    if (Found->m_Key == 0)
    {
        *Found = { Key, static_cast<uint16_t>(Level), static_cast<uint16_t>(Probe), 0 };
    }

    Found->m_Level = std::min(Found->m_Level, static_cast<uint16_t>(Level));
    ++Found->m_UseCount;

    return static_cast<uint16_t>(Found - m_Places.begin());
}

/** @brief 0x14072BCF0 (read). */
uint16_t PppiManager::Compiler::FindNearest(const ProbeMap& Map, const GridPoint& Hole, int32_t Width) noexcept
{
    uint16_t Nearest = kNoProbe;
    int32_t LeastDistance = std::numeric_limits<int32_t>::max();

    ForEachPlace(Width,
                 [&](const GridPoint& Place, size_t Index)
                 {
                     const GridPoint Offset = Place + Hole * -1;
                     const int32_t Distance = Offset.m_X * Offset.m_X + Offset.m_Y * Offset.m_Y + Offset.m_Z * Offset.m_Z;

                     if (Map[Index] != kNoProbe && Distance < LeastDistance)
                     {
                         Nearest = Map[Index];
                         LeastDistance = Distance;
                     }
                 });

    return Nearest;
}

/** @brief 0x14072A550 (read). */
void PppiManager::Compiler::AddBlock(const uint32_t* Probes, const Cell& Place, int32_t Level, int32_t Width, ProbeMap& Map)
{
    static constexpr uint32_t kNone = ~0u;
    const int32_t Step = Place.m_Size / 2;
    Map.fill(kNoProbe);

    ForEachPlace(Width,
                 [&](const GridPoint& Offset, size_t Index)
                 {
                     if (Probes[Index] != kNone)
                     {
                         Map[Index] = AddProbe(Probes[Index], Place.m_Origin + Offset * Step, Level);
                     }
                 });

    ForEachPlace(Width,
                 [&](const GridPoint& Offset, size_t Index)
                 {
                     const PlaceAndLevel Hole = { Place.m_Origin + Offset * Step, Level };

                     if (Map[Index] != kNoProbe || m_Set.m_Holes.contains(Hole))
                     {
                         return;
                     }

                     if (const uint16_t Nearest = FindNearest(Map, Offset, Width); Nearest != kNoProbe)
                     {
                         m_Set.m_Holes.emplace(Hole, Nearest);
                     }
                 });
}

/** @brief 0x14072A9F0 (read). */
void PppiManager::Compiler::AddNode(const ProbeNode& Source, const Cell& Place, int32_t Level)
{
    AddBlock(Source.m_Probes, Place, Level, kBlockSize, m_Set.m_NodeMaps[static_cast<size_t>(&Source - m_Set.m_Nodes)]);

    for (size_t Child = 0; Child < std::size(Source.m_Children); ++Child)
    {
        if (Source.m_Children[Child] != ProbeNode::kNoChild)
        {
            AddNode(*(&Source + Source.m_Children[Child]), Place.GetChild(Child), Level - 1);
        }
    }
}

bool PppiManager::Compiler::Run(void)
{
    const auto* Octree = m_Set.m_ProbeSet->m_InterpolationData.Get<ProbeOctreeHeader>();
    const std::span<const ProbeNode> Nodes = Octree->GetNodes();
    uint32_t Corners[kBlockTexels] = {};
    const uint32_t* pCorners = Octree->GetRootProbes();

    if (!Nodes.empty())
    {
        m_Set.m_Nodes = Nodes.data();
        m_Set.m_NodeMaps.resize(Nodes.size());
        AddNode(Nodes.front(), m_Set.m_Cell, kProbeSetLevels - 2);

        // The set as one part of the node above it: only its corners.
        ForEachPlace(2, [&Corners, &Nodes](const GridPoint& Place, size_t Index)
                     { Corners[Index] = Nodes.front().m_Probes[GetIndex(Place * 2, kBlockSize)]; });
        pCorners = Corners;
    }

    AddBlock(pCorners, { m_Set.m_Cell.m_Origin, m_Set.m_Cell.m_Size * 2 }, kProbeSetLevels - 1, 2, m_Set.m_CornerMap);

    if (m_Places.size() >= kNoProbe)
    {
        return false;
    }

    m_Set.m_Probes.resize(m_Places.size());

    for (size_t Index = 0; Index < m_Places.size(); ++Index)
    {
        const PlaceOfProbe& Source = m_Places[Index];
        PlacedProbe& Probe = m_Set.m_Probes[Index];
        Probe.m_PlaceKey = Source.m_Key;
        Probe.m_Level = Source.m_Level;
        Probe.m_bIsVirtual = Source.m_Probe >= m_ProbeCount;
        Probe.m_Probe = Source.m_Probe;
        Probe.m_Texels.reserve(Source.m_UseCount);

        if (Source.m_UseCount != 0)
        {
            m_Set.m_ProbesByPlace.push_back(&Probe);
        }
    }

    std::ranges::sort(m_Set.m_ProbesByPlace, {}, &PlacedProbe::m_PlaceKey);

    return true;
}

// ---- the blocks of the atlas ---------------------------------------------------------------------------------------

PppiManager::PppiManager(void)
    : m_Indirection(static_cast<size_t>(kWindowSize * kWindowSize * kWindowSize * kWindowCount)),
      m_IsTexelTaken(static_cast<size_t>(kAtlasSize * kAtlasSize * kAtlasSize))
{
    for (std::vector<HalfColour>& Colour : m_Atlas)
    {
        Colour.resize(m_IsTexelTaken.size());
    }
}

PppiManager::~PppiManager(void) = default;

/** @brief 0x140729390 (read). @return the empty block when there is none left. */
GridPoint PppiManager::AllocateBlock(void)
{
    int32_t Block = m_NextBlock;

    if (!m_FreeBlocks.empty())
    {
        Block = m_FreeBlocks.back();
        m_FreeBlocks.pop_back();
    }
    else if (m_NextBlock < kBlockCount)
    {
        ++m_NextBlock;
    }
    else
    {
        return m_EmptyBlock;
    }

    return GridPoint{ Block % kBlocksPerAxis, Block / kBlocksPerAxis % kBlocksPerAxis, Block / (kBlocksPerAxis * kBlocksPerAxis) } *
           kBlockSize;
}

/** @brief In 0x14072E400 (read). */
void PppiManager::FreeBlock(const GridPoint& Block)
{
    if (Block != m_EmptyBlock)
    {
        const GridPoint Place = { Block.m_X / kBlockSize, Block.m_Y / kBlockSize, Block.m_Z / kBlockSize };
        m_FreeBlocks.push_back(static_cast<int32_t>(GetIndex(Place, kBlocksPerAxis)));
    }
}

/**
 * @brief 0x14072DAA0 (read). Retail also notes for each texel how much of the sky its probe sees; nothing reads that (inferred: only
 * 0x140717FB0 names the memory).
 */
void PppiManager::ClearBlock(const GridPoint& Block)
{
    ForEachPlace(kBlockSize,
                 [this, &Block](const GridPoint& Offset, size_t)
                 {
                     for (std::vector<HalfColour>& Colour : m_Atlas)
                     {
                         Colour[GetIndex(Block + Offset, kAtlasSize)] = {};
                     }
                 });

    m_ChangedAtlas.Add({ Block, Block + GridPoint{ kBlockSize, kBlockSize, kBlockSize } });
}

/** @brief The texel gets its light from the probe, unless it has one already. 0x140728F40 (read). */
void PppiManager::ClaimTexel(CompiledProbeSet& Set, uint16_t Probe, const Texel& Place)
{
    const size_t Index = GetIndex(Place.m_Place, kAtlasSize);

    if (m_IsTexelTaken[Index])
    {
        return;
    }

    m_IsTexelTaken[Index] = true;
    Set.m_AtlasBox.Add({ Place.m_Place, Place.m_Place + GridPoint{ 1, 1, 1 } });
    Set.m_AtlasTexels.push_back({ static_cast<uint32_t>(Index), Probe });
}

/**
 * @brief Sets that lie side by side have probes at the same places. One of them gives its light to all texels of a place, so that no seam
 * shows. 0x1407290C0 (read).
 */
void PppiManager::ShareOutTexels(CompiledProbeSet& Set)
{
    for (const PlacedProbe* Probe : Set.m_ProbesByPlace)
    {
        if (Probe->m_pAtSamePlace->front() != Probe)
        {
            continue;
        }

        for (const PlacedProbe* Same : *Probe->m_pAtSamePlace)
        {
            for (const Texel& Place : Same->m_Texels)
            {
                ClaimTexel(Set, Probe->m_Probe, Place);
            }
        }
    }
}

/**
 * @brief Gives a texel without a probe the light of the nearest one. The same place may be a hole in a neighbour, too, which then has to
 * have the same light: the newest set that knows the hole says which. Retail asks all sets for it, one after the other; here only those
 * that reach the place. In 0x1407281D0 (read).
 */
void PppiManager::FillHole(const GridPoint& Place, const Texel& Target)
{
    CompiledProbeSet* Owner = nullptr;
    uint16_t Nearest = kNoProbe;

    const auto GetCorner = [&Place](size_t Neighbour, const auto Axis)
    {
        // A place on the side of a set belongs to the one before it as well.
        const int32_t Corner = Place.*Axis >= 0 ? Place.*Axis / kProbeSetSize : -((kProbeSetSize - 1 - Place.*Axis) / kProbeSetSize);

        return (Corner - GetPart(Neighbour).*Axis) * kProbeSetSize;
    };

    for (size_t Neighbour = 0; Neighbour < ProbeOctreeHeader::kChildrenPerNode; ++Neighbour)
    {
        const GridPoint Corner = { GetCorner(Neighbour, &GridPoint::m_X), GetCorner(Neighbour, &GridPoint::m_Y),
                                   GetCorner(Neighbour, &GridPoint::m_Z) };
        const auto Sets = m_SetsAt.find(Corner);

        for (size_t Index = 0; Sets != m_SetsAt.end() && Index < Sets->second.size(); ++Index)
        {
            CompiledProbeSet* Set = Sets->second[Index];
            const auto Found = Set->m_Holes.find({ Place, Target.m_Level });

            if (Found != Set->m_Holes.end() && (Owner == nullptr || Set->m_Age > Owner->m_Age))
            {
                Owner = Set;
                Nearest = Found->second;
            }
        }
    }

    if (Owner != nullptr)
    {
        ClaimTexel(*Owner, Owner->m_Probes[Nearest].m_Probe, Target);
    }
}

/** @brief 0x1407281D0 (read). */
void PppiManager::FillHoles(const ProbeMap& Map, const GridPoint& Block, const Cell& Place, int32_t Level, int32_t Width)
{
    ForEachPlace(Width,
                 [&](const GridPoint& Offset, size_t Index)
                 {
                     if (Map[Index] == kNoProbe)
                     {
                         FillHole(Place.m_Origin + Offset * (Place.m_Size / 2), { Block + Offset, Level });
                     }
                 });
}

/** @brief 0x1407284B0 (read). A part of the tree is missing where the atlas was full. */
void PppiManager::FillHoles(CompiledProbeSet& Set, const ProbeNode& Source, const Node& Target, const Cell& Place, int32_t Level)
{
    FillHoles(Set.m_NodeMaps[static_cast<size_t>(&Source - Set.m_Nodes)], Target.m_Block, Place, Level, kBlockSize);

    for (size_t Child = 0; Child < std::size(Source.m_Children); ++Child)
    {
        if (Source.m_Children[Child] != ProbeNode::kNoChild && Target.m_Children[Child] != nullptr)
        {
            FillHoles(Set, *(&Source + Source.m_Children[Child]), *Target.m_Children[Child], Place.GetChild(Child), Level - 1);
        }
    }
}

/** @brief The texels without a probe get the light of the nearest one. 0x14072F540 with 0x140728090 (read). */
void PppiManager::FillHoles(void)
{
    for (CompiledProbeSet* Set : m_Newest)
    {
        const Node* Self = Set->m_Parent->m_Children[Set->m_ChildOfParent].get();

        if (Set->m_Nodes != nullptr && Self != nullptr)
        {
            FillHoles(*Set, *Set->m_Nodes, *Self, Set->m_Cell, kProbeSetLevels - 2);
        }

        FillHoles(Set->m_CornerMap, Set->m_Parent->m_Block + GetPart(Set->m_ChildOfParent),
                  { Set->m_Cell.m_Origin, Set->m_Cell.m_Size * 2 }, kProbeSetLevels - 1, 2);
    }
}

void PppiManager::UpdateAtlas(const RadProbeSetCore& ProbeSet, std::span<const ProbeLight> Light, bool bIsNew)
{
    const auto Found = m_ProbeSets.find(&ProbeSet);

    if (Found == m_ProbeSets.end() || Light.empty())
    {
        return;
    }

    if (std::exchange(m_bHasToFillHoles, false))
    {
        FillHoles();
    }

    CompiledProbeSet& Set = *Found->second;

    if (Set.m_bIsWritten && !bIsNew)
    {
        return;
    }

    if (!std::exchange(Set.m_bHasTexels, true))
    {
        ShareOutTexels(Set);
    }

    if (!Set.m_AtlasBox.IsEmpty())
    {
        m_ChangedAtlas.Add(Set.m_AtlasBox);
    }

    for (const CompiledProbeSet::AtlasTexel& Target : Set.m_AtlasTexels)
    {
        for (size_t Colour = 0; Colour < kColourCount; ++Colour)
        {
            const __m128i Halves = PackHalf4(_mm_load_ps(Light[Target.m_Probe].m_Coefficients[Colour]));
            _mm_storel_epi64(reinterpret_cast<__m128i*>(&m_Atlas[Colour][Target.m_Index]), Halves);
        }
    }

    Set.m_bIsWritten = true;
}

// ---- the trees -----------------------------------------------------------------------------------------------------

std::unique_ptr<PppiManager::Node>& PppiManager::GetRoot(const Cell& Place) noexcept
{
    const GridPoint Moved = Place.m_Origin + GridPoint{ kRootOffset, kRootOffset, kRootOffset };

    return m_Roots[GetIndex({ Moved.m_X / kRootSize, Moved.m_Y / kRootSize, Moved.m_Z / kRootSize }, kRootsPerAxis)];
}

/** @brief Which part of a node a place lies in, when each part is Half voxels wide. */
size_t PppiManager::GetPartWith(const Cell& Place, int32_t Half) noexcept
{
    const auto GetSide = [Half](int32_t Origin) { return (Origin + kRootOffset) / Half % 2; };

    return GetIndex({ GetSide(Place.m_Origin.m_X), GetSide(Place.m_Origin.m_Y), GetSide(Place.m_Origin.m_Z) }, 2);
}

/** @brief 0x140728840 (read). */
PppiManager::Node& PppiManager::UseNode(std::unique_ptr<Node>& Slot, bool bHasBlock)
{
    if (Slot == nullptr)
    {
        Slot = std::make_unique<Node>();
        Slot->m_Block = bHasBlock ? AllocateBlock() : m_EmptyBlock;
    }

    ++Slot->m_ReferenceCount;

    return *Slot;
}

/** @brief 0x14072E400 (read). */
void PppiManager::ReleaseNode(std::unique_ptr<Node>& Slot)
{
    if (--Slot->m_ReferenceCount == 0)
    {
        FreeBlock(Slot->m_Block);
        Slot.reset();
    }
}

/** @brief 0x140728E60 with 0x140728650 (read). */
void PppiManager::AddNodes(CompiledProbeSet& Set, const ProbeNode& Source, std::unique_ptr<Node>& Target, int32_t Level)
{
    if (!HasFreeBlock())
    {
        return;
    }

    Node& Self = UseNode(Target, true);
    const ProbeMap& Map = Set.m_NodeMaps[static_cast<size_t>(&Source - Set.m_Nodes)];

    ForEachPlace(kBlockSize,
                 [&](const GridPoint& Offset, size_t Index)
                 {
                     if (Map[Index] != kNoProbe)
                     {
                         Set.m_Probes[Map[Index]].m_Texels.push_back({ Self.m_Block + Offset, Level });
                     }
                 });

    if (++Self.m_UserCount == 1)
    {
        ClearBlock(Self.m_Block);
    }

    for (size_t Child = 0; Child < std::size(Source.m_Children); ++Child)
    {
        if (Source.m_Children[Child] != ProbeNode::kNoChild)
        {
            AddNodes(Set, *(&Source + Source.m_Children[Child]), Self.m_Children[Child], Level - 1);
        }
    }
}

/** @brief 0x14072E8E0 (read). */
void PppiManager::RemoveNodes(CompiledProbeSet& Set, const ProbeNode& Source, std::unique_ptr<Node>& Target)
{
    if (Target == nullptr)
    {
        return;
    }

    for (size_t Child = 0; Child < std::size(Source.m_Children); ++Child)
    {
        if (Source.m_Children[Child] != ProbeNode::kNoChild)
        {
            RemoveNodes(Set, *(&Source + Source.m_Children[Child]), Target->m_Children[Child]);
        }
    }

    --Target->m_UserCount;
    ReleaseNode(Target);
}

/**
 * @brief Puts the probes of a set among those of all sets: behind others at the same place that are as detailed. 0x140728CA0 (read), where
 * all are in one long list.
 */
void PppiManager::InsertByPlace(CompiledProbeSet& Set)
{
    const auto GetOrder = [](const PlacedProbe* Probe) { return std::pair(Probe->m_Level, Probe->m_bIsVirtual); };
    size_t Next = 0;
    const ProbesAtPlace* pLast = nullptr;

    for (PlacedProbe* Probe : Set.m_ProbesByPlace)
    {
        // Two of the same set stay in the order in which they come.
        ProbesAtPlace& Place = m_Places[Probe->m_PlaceKey];
        Next = std::exchange(pLast, &Place) == &Place ? Next : 0;

        while (Next < Place.size() && GetOrder(Probe) >= GetOrder(Place[Next]))
        {
            ++Next;
        }

        Place.insert(Place.begin() + static_cast<ptrdiff_t>(Next), Probe);
        Probe->m_pAtSamePlace = &Place;
        ++Next;
    }
}

/** @brief 0x14072E1E0 (read). */
void PppiManager::PlaceProbes(CompiledProbeSet& Set)
{
    InsertByPlace(Set);
    Node& Parent = *Set.m_Parent;

    if (Set.m_Nodes != nullptr)
    {
        AddNodes(Set, *Set.m_Nodes, Parent.m_Children[Set.m_ChildOfParent], kProbeSetLevels - 2);
    }

    const GridPoint Block = Parent.m_Block + GetPart(Set.m_ChildOfParent);

    ForEachPlace(2,
                 [&Set, &Block](const GridPoint& Offset, size_t Index)
                 {
                     if (Set.m_CornerMap[Index] != kNoProbe)
                     {
                         Set.m_Probes[Set.m_CornerMap[Index]].m_Texels.push_back({ Block + Offset, kProbeSetLevels - 1 });
                     }
                 });

    if (++Parent.m_UserCount == 1)
    {
        ClearBlock(Parent.m_Block);
    }
}

const char* PppiManager::AddProbeSet(const RadProbeSetCore& ProbeSet)
{
    const RadProbeSetMetaData& Meta = ProbeSet.m_MetaData;

    if (HasProbeSet(ProbeSet))
    {
        return "the probe set is there already";
    }

    if (ProbeSet.m_InterpolationData.m_Type != RadDataType::OctreeInterpolation || Meta.m_CellAxes[0][0] <= 0.0f)
    {
        return "the probe set is no octree";
    }

    const float VoxelSize = Meta.m_CellAxes[0][0] / static_cast<float>(kProbeSetSize);

    if (m_VoxelSize > 0.0f && m_VoxelSize != VoxelSize)
    {
        return "the probe set has another voxel size than those before it";
    }

    auto Added = std::make_unique<CompiledProbeSet>();
    CompiledProbeSet& Set = *Added;
    Set.m_ProbeSet = &ProbeSet;
    Set.m_Cell.m_Size = kProbeSetSize;

    for (size_t Axis = 0; Axis < std::size(kAxes); ++Axis)
    {
        // Retail does not look at either of the two, and would write beside its textures.
        const float Place = std::floor(Meta.m_Origin[Axis] / VoxelSize + 0.5f);
        const bool bIsInside = Place >= static_cast<float>(-kRootOffset) && Place < static_cast<float>(kRootOffset);

        if (!bIsInside || static_cast<int32_t>(Place) % kProbeSetSize != 0)
        {
            return "the probe set lies outside the grid, or not on it";
        }

        Set.m_Cell.m_Origin.*kAxes[Axis] = static_cast<int32_t>(Place);
    }

    if (!Compiler(Set).Run())
    {
        return "the probe set has too many probes";
    }

    // The first block stays black: what has no probes points to it.
    if (!std::exchange(m_bHasEmptyBlock, true))
    {
        m_EmptyBlock = AllocateBlock();
        ClearBlock(m_EmptyBlock);
    }

    m_VoxelSize = VoxelSize;

    // Down to the node above the set. 0x140728D60 (read).
    static constexpr int32_t kLargestWithBlock = 2;
    std::unique_ptr<Node>* Slot = &GetRoot(Set.m_Cell);

    for (int32_t Half = kRootSize / kProbeSetSize / 2; Half != 0; Half /= 2)
    {
        Node& Self = UseNode(*Slot, Half <= kLargestWithBlock);
        Set.m_ChildOfParent = GetPartWith(Set.m_Cell, Half * kProbeSetSize);
        Set.m_Parent = &Self;
        Slot = &Self.m_Children[Set.m_ChildOfParent];
    }

    PlaceProbes(Set);
    WriteProbeSet(Set.m_Parent, Slot->get(), Set.m_Cell, kWindowCount, m_Center, false);
    Set.m_Age = m_NextAge++;
    m_SetsAt[Set.m_Cell.m_Origin].push_back(&Set);
    m_Newest.push_front(&Set);
    m_ProbeSets.emplace(&ProbeSet, std::move(Added));

    return nullptr;
}

void PppiManager::RemoveProbeSet(const RadProbeSetCore& ProbeSet)
{
    const auto Found = m_ProbeSets.find(&ProbeSet);

    if (Found == m_ProbeSets.end())
    {
        return;
    }

    // All texels are shared out anew: some of the others got their light from this set. 0x14072A180 (read).
    for (CompiledProbeSet* Other : m_Newest)
    {
        for (const CompiledProbeSet::AtlasTexel& Freed : Other->m_AtlasTexels)
        {
            m_IsTexelTaken[Freed.m_Index] = false;
        }

        Other->m_AtlasTexels.clear();
        Other->m_bHasTexels = false;
    }

    m_bHasToFillHoles = true;

    // Its nodes and probes. 0x14072EF70 (read).
    CompiledProbeSet& Set = *Found->second;
    --Set.m_Parent->m_UserCount;

    if (Set.m_Nodes != nullptr)
    {
        RemoveNodes(Set, *Set.m_Nodes, Set.m_Parent->m_Children[Set.m_ChildOfParent]);
    }

    for (PlacedProbe* Probe : Set.m_ProbesByPlace)
    {
        std::erase(*Probe->m_pAtSamePlace, Probe);

        if (Probe->m_pAtSamePlace->empty())
        {
            m_Places.erase(Probe->m_PlaceKey);
        }
    }

    m_Newest.remove(&Set);
    std::erase(m_SetsAt[Set.m_Cell.m_Origin], &Set);

    // The way down to it, the last node first. 0x14072E7E0 (read).
    const Cell Place = Set.m_Cell;
    std::vector<std::unique_ptr<Node>*> Way = { &GetRoot(Place) };

    for (int32_t Half = kRootSize / kProbeSetSize / 2; Half != 1; Half /= 2)
    {
        Way.push_back(&(*Way.back())->m_Children[GetPartWith(Place, Half * kProbeSetSize)]);
    }

    const size_t Child = Set.m_ChildOfParent;
    ReleaseNode(*Way.back());

    // The slot is only there as long as the nodes above it, so its place in the textures is written first.
    const Node* Parent = Way.back()->get();
    WriteProbeSet(Parent, Parent != nullptr ? Parent->m_Children[Child].get() : nullptr, Place, kWindowCount, m_Center, Parent == nullptr);

    while (Way.size() > 1)
    {
        Way.pop_back();
        ReleaseNode(*Way.back());
    }

    m_ProbeSets.erase(Found);

    if (m_ProbeSets.empty())
    {
        m_VoxelSize = 0.0f;
    }
}

// ---- the indirection -----------------------------------------------------------------------------------------------

void PppiManager::ForgetChanges(void) noexcept
{
    m_ChangedAtlas = {};
    m_ChangedWindows.fill({});
}

/** @brief Half as wide as a window is: 32 voxels in the first, twice as many in each after it. */
static constexpr int32_t GetReach(int32_t Window) noexcept
{
    return (PppiManager::kWindowSize << Window) / 2;
}

static GridBox MakeWindowBox(const GridPoint& Center, int32_t Window) noexcept
{
    const int32_t Reach = GetReach(Window);

    return { Center + GridPoint{ -Reach, -Reach, -Reach }, Center + GridPoint{ Reach, Reach, Reach } };
}

/** @brief 0x14072BC30 (read). */
bool PppiManager::IsInWindow(const GridPoint& Center, const Cell& Place, int32_t Window) noexcept
{
    const GridBox Outer = MakeWindowBox(Center, Window);
    const GridBox Inner = Place.GetBox();

    return std::ranges::all_of(kAxes, [&Outer, &Inner](const auto Axis)
                               { return Inner.m_Min.*Axis >= Outer.m_Min.*Axis && Inner.m_Max.*Axis <= Outer.m_Max.*Axis; });
}

PppiManager::BlockReference PppiManager::MakeReference(const Node& Self, int32_t Size) noexcept
{
    const auto ToBlocks = [](int32_t Texels) { return static_cast<uint8_t>(Texels / kBlockSize); };

    return { { ToBlocks(Self.m_Block.m_X), ToBlocks(Self.m_Block.m_Y), ToBlocks(Self.m_Block.m_Z) }, static_cast<uint8_t>(Size) };
}

void PppiManager::WriteCube(const GridPoint& Origin, int32_t Size, const BlockReference& Value)
{
    for (int32_t Z = 0; Z < Size; ++Z)
    {
        for (int32_t Y = 0; Y < Size; ++Y)
        {
            const size_t Row = GetIndex(Origin + GridPoint{ 0, Y, Z }, kWindowSize);
            std::fill_n(m_Indirection.begin() + static_cast<ptrdiff_t>(Row), Size, Value);
        }
    }
}

/** @brief A node, and where it is not divided, itself. @param Place counted from the set's own corner. 0x140730300 (read). */
void PppiManager::WriteNode(const Node& Self, const Cell& Place, const WindowTarget& Target)
{
    const BlockReference Value = MakeReference(Self, Place.m_Size);
    const auto GetTexel = [&Target](const GridPoint& Offset, int32_t Window)
    {
        return Target.m_Origins[static_cast<size_t>(Window)] +
               GridPoint{ Offset.m_X >> Window, Offset.m_Y >> Window, Offset.m_Z >> Window };
    };

    // In a window with voxels as large as the node its parts do not show.
    for (int32_t Window = Target.m_First; Window < Target.m_End; ++Window)
    {
        if (Place.m_Size >> Window == 1)
        {
            WriteCube(GetTexel(Place.m_Origin, Window), 1, Value);
            break;
        }
    }

    for (size_t Child = 0; Child < Self.m_Children.size(); ++Child)
    {
        const Cell Part = Place.GetChild(Child);

        if (Self.m_Children[Child] != nullptr)
        {
            WriteNode(*Self.m_Children[Child], Part, Target);
            continue;
        }

        for (int32_t Window = Target.m_First; Window < Target.m_End && Part.m_Size >> Window != 0; ++Window)
        {
            WriteCube(GetTexel(Part.m_Origin, Window), Part.m_Size >> Window, Value);
        }
    }
}

/**
 * @brief The place of a probe set, whether it has one or not. 0x14072F020 (read).
 * @param Window the only one, or kWindowCount for all that it lies in.
 */
void PppiManager::WriteProbeSet(const Node* Parent, const Node* Self, const Cell& Place, int32_t Window, const GridPoint& Center,
                                bool bClear)
{
    const bool bIsForAll = Window == kWindowCount;
    WindowTarget Target = { bIsForAll ? 0 : Window, bIsForAll ? kWindowCount : Window + 1, {} };

    if (!m_bHasCenter)
    {
        return;
    }

    while (Target.m_First < Target.m_End && !IsInWindow(Center, Place, Target.m_First))
    {
        ++Target.m_First;
    }

    for (int32_t Index = Target.m_First; Index < Target.m_End; ++Index)
    {
        const auto GetTexel = [Index](int32_t Axis) { return Axis / (1 << Index) & (kWindowSize - 1); };
        const int32_t Size = std::max(kProbeSetSize >> Index, 1);
        GridPoint& Origin = Target.m_Origins[static_cast<size_t>(Index)];
        Origin = { GetTexel(Place.m_Origin.m_X), GetTexel(Place.m_Origin.m_Y), GetTexel(Place.m_Origin.m_Z) + Index * kWindowSize };
        m_ChangedWindows[static_cast<size_t>(Index)].Add({ Origin, Origin + GridPoint{ Size, Size, Size } });

        if (bClear || Self == nullptr)
        {
            WriteCube(Origin, Size, bClear ? BlockReference() : MakeReference(*Parent, kProbeSetSize * 2));
        }
    }

    if (bClear || Self == nullptr || Target.m_First == Target.m_End)
    {
        return;
    }

    // The last window has voxels of 64: there the set is only a part of the node above it.
    if (Target.m_End == kWindowCount)
    {
        WriteCube(Target.m_Origins.back(), 1, MakeReference(*Parent, kProbeSetSize * 2));
    }

    WriteNode(*Self, { {}, kProbeSetSize }, Target);
}

/** @brief 0x140730130 (read). */
void PppiManager::WriteTree(const Node* Parent, const Node* Self, const Cell& Place, const GridBox& Box, int32_t Window,
                            const GridPoint& Center, bool bClear)
{
    if (Place.m_Size == kProbeSetSize)
    {
        WriteProbeSet(Parent, Self, Place, Window, Center, bClear);
        return;
    }

    for (size_t Child = 0; Self != nullptr && Child < Self->m_Children.size(); ++Child)
    {
        const Cell Part = Place.GetChild(Child);

        if (Part.GetBox().Overlaps(Box))
        {
            WriteTree(Self, Self->m_Children[Child].get(), Part, Box, Window, Center, bClear);
        }
    }
}

/** @brief 0x14072FDC0 (read). */
void PppiManager::FillWindow(const GridBox& Box, int32_t Window, const GridPoint& Center, bool bClear)
{
    for (size_t Index = 0; Index < m_Roots.size(); ++Index)
    {
        const auto Width = static_cast<size_t>(kRootsPerAxis);
        const GridPoint Place = { static_cast<int32_t>(Index % Width), static_cast<int32_t>(Index / Width % Width),
                                  static_cast<int32_t>(Index / (Width * Width)) };
        const Cell Root = { Place * kRootSize + GridPoint{ -kRootOffset, -kRootOffset, -kRootOffset }, kRootSize };

        if (Root.GetBox().Overlaps(Box))
        {
            WriteTree(nullptr, m_Roots[Index].get(), Root, Box, Window, Center, bClear);
        }
    }
}

void PppiManager::UpdateIndirection(const float (&Center)[3])
{
    if (m_ProbeSets.empty())
    {
        return;
    }

    const float Step = m_VoxelSize * static_cast<float>(kProbeSetSize);
    const GridPoint Old = m_Center;
    const bool bHadCenter = std::exchange(m_bHasCenter, true);

    for (size_t Axis = 0; Axis < std::size(kAxes); ++Axis)
    {
        m_Center.*kAxes[Axis] = static_cast<int32_t>(std::floor(Center[Axis] / Step + 0.5f)) * kProbeSetSize;
    }

    if (bHadCenter && m_Center == Old)
    {
        return;
    }

    for (int32_t Window = 0; Window < kWindowCount; ++Window)
    {
        const GridBox After = MakeWindowBox(m_Center, Window);
        GridBox Current = MakeWindowBox(Old, Window);

        // What was in a window that is left altogether stays in the texture where the new one has no probes. Retail does the same.
        if (!bHadCenter || !After.Overlaps(Current))
        {
            FillWindow(After, Window, m_Center, false);
            continue;
        }

        // One axis after the other: what is left behind is cleared, and what is new takes its place.
        for (const auto Axis : kAxes)
        {
            GridBox Left = Current;
            GridBox Entered = Current;

            if (m_Center.*Axis < Old.*Axis)
            {
                Left.m_Min.*Axis = After.m_Max.*Axis;
                Entered.m_Min.*Axis = After.m_Min.*Axis;
                Entered.m_Max.*Axis = Current.m_Min.*Axis;
            }
            else if (m_Center.*Axis > Old.*Axis)
            {
                Left.m_Max.*Axis = After.m_Min.*Axis;
                Entered.m_Min.*Axis = Current.m_Max.*Axis;
                Entered.m_Max.*Axis = After.m_Max.*Axis;
            }
            else
            {
                continue;
            }

            FillWindow(Left, Window, Old, true);
            FillWindow(Entered, Window, m_Center, false);
            Current.m_Min.*Axis = After.m_Min.*Axis;
            Current.m_Max.*Axis = After.m_Max.*Axis;
        }
    }
}

} // namespace Enlighten
