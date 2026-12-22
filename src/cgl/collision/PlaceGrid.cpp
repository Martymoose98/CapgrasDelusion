#include "cgl/collision/PlaceGrid.h"

#include "capgras/Log.h"
#include "cgl/collision/BoxTests.h"

namespace cgl::collision
{

static constexpr int32_t kCellsPerBlock = 64;
static constexpr int32_t kLevelShiftX[PlaceGrid::kLevels] = {
    0, 32, 32, 0, 21, 64, 21, 42
}; // 0x140AC7510: keeps the levels apart in the table
static constexpr int32_t kLevelShiftZ[PlaceGrid::kLevels] = { 0, 0, 32, 32, 21, 21, 42, 42 }; // 0x140AC7530
static constexpr int32_t kMostBlocks = 32; // 0x1400963E0 keeps six bits of a block's number
static constexpr float kHalf = 0.5f;
static constexpr float kShortestWay = 0.000001f; // 0x140098160: a line that is shorter along an axis counts as this long
static constexpr float kParallel = 0.0000001f;   // 0x140098160

PlaceGrid::PlaceGrid(int32_t MaxEntries) : m_Cells(kMaxCells), m_Entries(MaxEntries)
{
    float Size = kSmallestCell;

    for (float& CellSize : m_CellSizes)
    {
        CellSize = Size;
        Size = Size + Size;
    }

    m_CellSizes.back() = kLargestCell;

    m_FreeCells.reserve(m_Cells.size());

    for (Cell& Free : m_Cells)
    {
        m_FreeCells.push_back(&Free);
    }

    for (Entry& Free : m_Entries)
    {
        Free.m_pNext = &Free + 1;
    }

    if (!m_Entries.empty())
    {
        m_Entries.back().m_pNext = nullptr;
        m_pFreeEntries = m_Entries.data();
    }

    m_Found.reserve(m_Entries.size());
}

static int32_t ToCell(float Place, float Size) noexcept { return static_cast<int32_t>(floorf(Place / Size)); }

PlaceGrid::CellKey PlaceGrid::FindCell(const AxisBox& Box) const noexcept
{
    const float Extent = fmaxf(Box.m_Max.m_X - Box.m_Min.m_X, Box.m_Max.m_Z - Box.m_Min.m_Z);
    int32_t Level = 0;

    while (Level < kLevels - 1 && !(GetCellSize(Level) >= Extent))
    {
        ++Level;
    }

    const float Size = GetCellSize(Level);
    CellKey Key = { Level, ToCell(Box.m_Min.m_X, Size), ToCell(Box.m_Min.m_Z, Size) };

    // One that lies in a single cell goes a level down, where it reaches into the next cell at most.
    if (Level > 0 && Level != kLevels - 1 && Key.m_X == ToCell(Box.m_Max.m_X, Size) && Key.m_Z == ToCell(Box.m_Max.m_Z, Size))
    {
        return { Level - 1, Key.m_X * 2, Key.m_Z * 2 };
    }

    return Key;
}

static int32_t WrapCell(int32_t Cell) noexcept
{
    const int32_t Rest = Cell % kCellsPerBlock;

    return Rest >= 0 ? Rest : Rest + kCellsPerBlock;
}

int32_t PlaceGrid::GetTablePlace(const CellKey& Key) noexcept
{
    return (WrapCell(Key.m_X + kLevelShiftX[Key.m_Level]) + WrapCell(Key.m_Z + kLevelShiftZ[Key.m_Level]) * kCellsPerBlock) % kTableSize;
}

/** @brief 0x140096750 (read). */
PlaceGrid::Cell* PlaceGrid::GetCell(const CellKey& Key) const noexcept
{
    const int32_t BlockX = Key.m_X / kCellsPerBlock;
    const int32_t BlockZ = Key.m_Z / kCellsPerBlock;

    for (Cell* pCell = m_Table[GetTablePlace(Key)]; pCell != nullptr; pCell = pCell->m_pNext)
    {
        if (pCell->m_Level == Key.m_Level && pCell->m_BlockX == BlockX && pCell->m_BlockZ == BlockZ)
        {
            return pCell;
        }
    }

    return nullptr;
}

/** @brief 0x1400963E0 (read). */
bool PlaceGrid::Insert(Entry& Thing) noexcept
{
    const CellKey Key = FindCell(Thing.m_Box);
    const int32_t BlockX = Key.m_X / kCellsPerBlock;
    const int32_t BlockZ = Key.m_Z / kCellsPerBlock;
    Cell* pCell = GetCell(Key);

    if (pCell == nullptr)
    {
        // Retail keeps six bits of the numbers and so never finds things again that are farther away than this, some 10 km.
        const bool IsTooFar = BlockX < -kMostBlocks || BlockX >= kMostBlocks || BlockZ < -kMostBlocks || BlockZ >= kMostBlocks;

        if (IsTooFar || m_FreeCells.empty())
        {
            capgras::Log("collision: no cell for a thing at %.1f %.1f", Thing.m_Box.m_Min.m_X, Thing.m_Box.m_Min.m_Z);

            return false;
        }

        pCell = m_FreeCells.back();
        m_FreeCells.pop_back();
        *pCell = { Key.m_Level, BlockX, BlockZ, 0, nullptr, m_Table[GetTablePlace(Key)] };
        m_Table[GetTablePlace(Key)] = pCell;
    }

    Thing.m_Level = Key.m_Level;
    Thing.m_BlockX = BlockX;
    Thing.m_BlockZ = BlockZ;
    Thing.m_TablePlace = GetTablePlace(Key);
    Thing.m_pNext = pCell->m_pFirst;
    pCell->m_pFirst = &Thing;
    ++m_LevelCounts[Key.m_Level];

    return true;
}

/** @brief 0x140097970 (read). */
void PlaceGrid::TakeOut(Entry& Thing) noexcept
{
    for (Cell** ppCell = &m_Table[Thing.m_TablePlace]; *ppCell != nullptr; ppCell = &(*ppCell)->m_pNext)
    {
        Cell* pCell = *ppCell;

        if (pCell->m_Level != Thing.m_Level || pCell->m_BlockX != Thing.m_BlockX || pCell->m_BlockZ != Thing.m_BlockZ)
        {
            continue;
        }

        for (Entry** ppEntry = &pCell->m_pFirst; *ppEntry != nullptr; ppEntry = &(*ppEntry)->m_pNext)
        {
            if (*ppEntry != &Thing)
            {
                continue;
            }

            *ppEntry = Thing.m_pNext;
            Thing.m_pNext = nullptr;
            --m_LevelCounts[Thing.m_Level];

            if (pCell->m_pFirst == nullptr)
            {
                *ppCell = pCell->m_pNext;
                m_FreeCells.push_back(pCell);
            }

            return;
        }
    }
}

PlaceGrid::Entry* PlaceGrid::Add(Instance& Placed, const AxisBox& Box) noexcept
{
    Entry* pThing = m_pFreeEntries;

    if (pThing == nullptr)
    {
        return nullptr;
    }

    Entry* pNextFree = pThing->m_pNext;
    *pThing = { Box, nullptr, &Placed, 0, 0, 0, 0 };

    if (!Insert(*pThing))
    {
        *pThing = {};
        pThing->m_pNext = pNextFree;

        return nullptr;
    }

    m_pFreeEntries = pNextFree;

    return pThing;
}

void PlaceGrid::Remove(Entry& Thing) noexcept
{
    TakeOut(Thing);
    Thing.m_pInstance = nullptr;
    Thing.m_pNext = m_pFreeEntries;
    m_pFreeEntries = &Thing;
}

void PlaceGrid::Move(Entry& Thing, const AxisBox& Box) noexcept
{
    const CellKey Key = FindCell(Box);

    if (Key.m_Level == Thing.m_Level && GetTablePlace(Key) == Thing.m_TablePlace && Key.m_X / kCellsPerBlock == Thing.m_BlockX &&
        Key.m_Z / kCellsPerBlock == Thing.m_BlockZ)
    {
        Thing.m_Box = Box;

        return;
    }

    TakeOut(Thing);
    Thing.m_Box = Box;
    Insert(Thing);
}

void PlaceGrid::StartSearch(void) noexcept
{
    ++m_Search;
    m_Found.clear();
}

/** @brief The things of a cell, or null if this search has been there. 0x140096340 (read). */
PlaceGrid::Entry* PlaceGrid::OpenCell(const CellKey& Key) noexcept
{
    Cell* pCell = GetCell(Key);

    if (pCell == nullptr || pCell->m_LastSearch == m_Search)
    {
        return nullptr;
    }

    pCell->m_LastSearch = m_Search;

    return pCell->m_pFirst;
}

/** @brief Goes along one axis from cell to cell; the way is counted from 0 at the start of a line to 1 at its end. */
struct CellWalk
{
    int32_t m_Cell;
    int32_t m_LastCell;
    int32_t m_Step;
    float m_NextBorder;
    float m_CellWay;
};

static CellWalk MakeWalk(float Start, float End, float Shift, float Size) noexcept
{
    const float Way = 1.0f / Larger(fabsf(End - Start), kShortestWay);
    const float From = Shift + Start;
    const int32_t First = ToCell(From, Size);
    const float Border = static_cast<float>(First) * Size;
    const float ToBorder = Start > End ? From - Border : Border + Size - From;

    return { First, ToCell(Shift + End, Size), End > Start ? 1 : Start > End ? -1 : 0, Way * ToBorder, Way * Size };
}

const std::vector<PlaceGrid::Entry*>& PlaceGrid::Find(const Segment& Ray) noexcept
{
    static constexpr int32_t kNeighbours = 4;
    const CVector& Start = Ray.m_Origin;
    const CVector End = Ray.m_Direction * Ray.m_Length + Start;

    StartSearch();

    for (int32_t Level = 0; Level < kLevels; ++Level)
    {
        if (m_LevelCounts[Level] <= 0)
        {
            continue;
        }

        const float Size = GetCellSize(Level);

        for (int32_t Neighbour = 0; Neighbour < kNeighbours; ++Neighbour)
        {
            CellWalk X = MakeWalk(Start.m_X, End.m_X, (Neighbour & 1) != 0 ? -Size : 0.0f, Size);
            CellWalk Z = MakeWalk(Start.m_Z, End.m_Z, (Neighbour & 2) != 0 ? -Size : 0.0f, Size);

            while (true)
            {
                for (Entry* pEntry = OpenCell({ Level, X.m_Cell, Z.m_Cell }); pEntry != nullptr; pEntry = pEntry->m_pNext)
                {
                    const AxisBox& Box = pEntry->m_Box;
                    BoxClip Clip;

                    if (ClipToBox(Start - (Box.m_Max + Box.m_Min) * kHalf, Ray.m_Direction, Ray.m_Length, (Box.m_Max - Box.m_Min) * kHalf,
                                  kParallel, Clip))
                    {
                        m_Found.push_back(pEntry);
                    }
                }

                CellWalk& Next = Z.m_NextBorder >= X.m_NextBorder ? X : Z;

                if (Next.m_Cell == Next.m_LastCell)
                {
                    break;
                }

                Next.m_Cell += Next.m_Step;
                Next.m_NextBorder = Next.m_NextBorder + Next.m_CellWay;
            }
        }
    }

    return m_Found;
}

const std::vector<PlaceGrid::Entry*>& PlaceGrid::Find(const Sphere& Ball) noexcept
{
    const CVector& Center = Ball.m_Center;
    const float Radius = Ball.m_Radius;

    StartSearch();

    for (int32_t Level = 0; Level < kLevels; ++Level)
    {
        if (m_LevelCounts[Level] <= 0)
        {
            continue;
        }

        const float Size = GetCellSize(Level);
        const float Factor = 1.0f / Size;
        const int32_t FirstZ = static_cast<int32_t>(floorf((Center.m_Z - Radius - Size) * Factor));
        const int32_t LastX = static_cast<int32_t>(ceilf(Factor * (Radius + Center.m_X)));
        const int32_t LastZ = static_cast<int32_t>(ceilf((Radius + Center.m_Z) * Factor));

        for (int32_t X = static_cast<int32_t>(floorf((Center.m_X - Radius - Size) * Factor)); X <= LastX; ++X)
        {
            for (int32_t Z = FirstZ; Z <= LastZ; ++Z)
            {
                for (Entry* pEntry = OpenCell({ Level, X, Z }); pEntry != nullptr; pEntry = pEntry->m_pNext)
                {
                    const CVector Nearest = Smaller(Larger(Center, pEntry->m_Box.m_Min), pEntry->m_Box.m_Max);

                    if (Radius * Radius >= LengthSquared(Nearest - Center))
                    {
                        m_Found.push_back(pEntry);
                    }
                }
            }
        }
    }

    return m_Found;
}

/** @brief Whether a box may touch a capsule: seen along the capsule, and along the way from its nearest point. */
static bool MayTouch(const Capsule& Moved, const AxisBox& Box) noexcept
{
    const float Middle = Moved.m_Length * kHalf;
    const CVector Center = (Box.m_Max + Box.m_Min) * kHalf;
    const CVector HalfSize = Box.m_Max - Center;
    const float Along = Dot(Center - (Moved.m_Direction * Middle + Moved.m_Origin), Moved.m_Direction);

    if (!(fabsf(Along) <= Dot(Absolute(Moved.m_Direction), HalfSize) + (Middle + Moved.m_Radius)))
    {
        return false;
    }

    const CVector Way = Moved.m_Direction * (Along + Middle) + Moved.m_Origin - Center;
    const float Squared = LengthSquared(Way);

    if (Moved.m_Radius * Moved.m_Radius >= Squared)
    {
        return true;
    }

    const float Factor = 1.0f / sqrtf(Squared);

    return Dot(Absolute(Way * Factor), HalfSize) + Moved.m_Radius >= Factor * Squared;
}

const std::vector<PlaceGrid::Entry*>& PlaceGrid::Find(const Capsule& Moved) noexcept
{
    const CVector& Start = Moved.m_Origin;
    const CVector End = Moved.m_Direction * Moved.m_Length + Start;
    const float MinX = Smaller(Start.m_X, End.m_X) - Moved.m_Radius;
    const float MinZ = Smaller(Start.m_Z, End.m_Z) - Moved.m_Radius;
    const float MaxX = Larger(Start.m_X, End.m_X) + Moved.m_Radius;
    const float MaxZ = Larger(Start.m_Z, End.m_Z) + Moved.m_Radius;

    StartSearch();

    for (int32_t Level = 0; Level < kLevels; ++Level)
    {
        if (m_LevelCounts[Level] <= 0)
        {
            continue;
        }

        const float Size = GetCellSize(Level);
        const int32_t LastX = ToCell(MaxX, Size);
        const int32_t LastZ = ToCell(MaxZ, Size);

        for (int32_t X = ToCell(MinX - Size, Size); X <= LastX; ++X)
        {
            for (int32_t Z = ToCell(MinZ - Size, Size); Z <= LastZ; ++Z)
            {
                for (Entry* pEntry = OpenCell({ Level, X, Z }); pEntry != nullptr; pEntry = pEntry->m_pNext)
                {
                    if (MayTouch(Moved, pEntry->m_Box))
                    {
                        m_Found.push_back(pEntry);
                    }
                }
            }
        }
    }

    return m_Found;
}

} // namespace cgl::collision
