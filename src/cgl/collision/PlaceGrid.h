#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "cgl/collision/Volumes.h"

namespace cgl::collision
{

struct Instance;

/**
 * @brief Finds what is near a place: eight grids over each other, seen from above, each with cells twice as large as those of the one
 * below. A thing is in one cell of the grid whose cells are at least as large as it is, the cell with the smaller corner of its box; so a
 * search has to look one cell further back. The cells that have something in them are in a table of 4,096 lists. The class has no type
 * information, the name is ours; at +0xE8 of the manager, 164,072 bytes.
 */
class PlaceGrid
{
public:
    static constexpr int32_t kLevels = 8;
    static constexpr float kSmallestCell = 5.0f;   // 0x140352650
    static constexpr float kLargestCell = 2048.0f; // the last one, for what fits nowhere else
    static constexpr int32_t kMaxCells = 4096;     // cells with something in them. Retail crashes at one more
    static constexpr int32_t kTableSize = 4096;

    /** @brief A thing in the grid. 48 bytes in retail. */
    struct Entry
    {
        AxisBox m_Box;
        Entry* m_pNext = nullptr;
        Instance* m_pInstance = nullptr;
        int32_t m_Level = 0;
        int32_t m_BlockX = 0; // in blocks of 64 cells
        int32_t m_BlockZ = 0;
        int32_t m_TablePlace = 0;
    };

    /** @brief 0x1400967E0 (read). */
    explicit PlaceGrid(int32_t MaxEntries);

    PlaceGrid(const PlaceGrid&) = delete;
    PlaceGrid& operator=(const PlaceGrid&) = delete;

    /** @brief Null if there is no room left. 0x140096680 (read). */
    Entry* Add(Instance& Placed, const AxisBox& Box) noexcept;

    /** @brief 0x140097AD0 (read). */
    void Remove(Entry& Thing) noexcept;

    /** @brief 0x140097720 (read). */
    void Move(Entry& Thing, const AxisBox& Box) noexcept;

    /** @brief Everything whose box a segment goes through. 0x140098160 (read): cell by cell along the line, four times, a cell apart. */
    const std::vector<Entry*>& Find(const Segment& Ray) noexcept;

    /** @brief Everything whose box a sphere touches. 0x140098A00 (read). */
    const std::vector<Entry*>& Find(const Sphere& Ball) noexcept;

    /** @brief Everything whose box a capsule may touch: the capsule against the box along five directions. 0x140097B40 (read). */
    const std::vector<Entry*>& Find(const Capsule& Moved) noexcept;

private:
    /** @brief A place in one of the grids. */
    struct CellKey
    {
        int32_t m_Level;
        int32_t m_X;
        int32_t m_Z;
    };

    /** @brief A cell with something in it. 32 bytes in retail. */
    struct Cell
    {
        int32_t m_Level = 0;
        int32_t m_BlockX = 0;
        int32_t m_BlockZ = 0;
        uint32_t m_LastSearch = 0;
        Entry* m_pFirst = nullptr;
        Cell* m_pNext = nullptr;
    };

    float GetCellSize(int32_t Level) const noexcept { return m_CellSizes[Level]; }
    CellKey FindCell(const AxisBox& Box) const noexcept;
    static int32_t GetTablePlace(const CellKey& Key) noexcept;
    Cell* GetCell(const CellKey& Key) const noexcept;
    bool Insert(Entry& Thing) noexcept;
    void TakeOut(Entry& Thing) noexcept;
    Entry* OpenCell(const CellKey& Key) noexcept;
    void StartSearch(void) noexcept;

    std::array<Cell*, kTableSize> m_Table = {};
    std::vector<Cell> m_Cells;
    std::vector<Cell*> m_FreeCells;
    std::vector<Entry> m_Entries;
    Entry* m_pFreeEntries = nullptr;
    std::array<float, kLevels> m_CellSizes = {};
    std::array<int32_t, kLevels> m_LevelCounts = {};
    uint32_t m_Search = 0;
    std::vector<Entry*> m_Found;
};

} // namespace cgl::collision
