#pragma once

#include <cstdint>
#include <span>
#include <string_view>

#include "libtp/math/KMath.h"

/** @brief The start of a table of the scripts (docs/formats/script_tables.md). The names are ours: the format has no type information. */
struct ScriptTableHeader
{
    static constexpr char kMagic[4] = { 'S', 'T', 'B', 'L' };

    char m_Magic[4];
    uint32_t m_Version_maybe; // 1
    uint32_t m_Unknown08;     // 0
    uint32_t m_AreaCount;
    uint32_t m_AreasOffset; // behind this header
    uint32_t m_Unknown14; // 0
    uint32_t m_Unknown18; // the same as m_SheetsOffset
    uint32_t m_SheetCount;
    uint32_t m_SheetsOffset;
    uint32_t m_Filler[11];
};

static_assert(sizeof(ScriptTableHeader) == 0x50);

/**
 * @brief A place that the scripts watch. Read in 0x140412300: the scripts know it by its number, and several with the same number are one
 * place.
 */
struct ScriptArea
{
    enum class Shape : uint32_t
    {
        Box = 0,
        Ball = 1,
        Cylinder = 2,
        Line = 4, // a gate between two points: what counts is to go through it
    };

    static constexpr uint32_t kShapeMask = 0xF;
    static constexpr uint32_t kHeightCounts = 0x10; // without it the place reaches up and down for ever

    tp::K_MATH::CVector m_Center; // of a line one end of it, and the first three floats behind it are the other end
    float m_Unknown0C;            // 1
    float m_HalfWidth;            // or the radius
    float m_HalfHeight;
    float m_HalfDepth; // of a line how far it reaches up and down
    float m_Angle;     // radians, to the left; of a line not 0 if the gate is in the floor
    char m_Name[32]; // by which the sheet "enemy_group" asks
    int32_t m_Number;
    uint32_t m_Flags;
    uint32_t m_Filler[6];

    Shape GetShape(void) const noexcept { return static_cast<Shape>(m_Flags & kShapeMask); }

    /**
     * @brief Whether somebody is in it, or goes through it. 0x140412300, 0x140410E60 and 0x140410510 (read).
     * @param Before where they were a frame ago; only a line asks for it.
     */
    bool IsReached(const tp::K_MATH::CVector& Now, const tp::K_MATH::CVector& Before) const noexcept;

    /** @brief How far it is from the middle to the edge, along a direction over the ground of a length of 1. In 0x140418E30 (read). */
    float GetWayToEdge(const tp::K_MATH::CVector& Direction) const noexcept;
};

static_assert(sizeof(ScriptArea) == 96);

/** @brief One sheet of the table. */
struct ScriptSheet
{
    char m_Name[32];
    uint32_t m_RowCount;
    uint32_t m_ColumnCount;
    uint32_t m_CellsOffset; // rows one after the other
    uint32_t m_Filler[5];
};

static_assert(sizeof(ScriptSheet) == 64);

/** @brief One cell: what it is and its value. */
struct ScriptCell
{
    enum class Kind : uint32_t
    {
        Empty = 0,
        Number = 1,
        Float = 2,
        Text = 3, // the value counts from the start of the table
    };

    Kind m_Kind;
    uint32_t m_Value;
};

static_assert(sizeof(ScriptCell) == 8);

/** @brief A .settbll or .settbl: sheets of cells that somebody else keeps in memory. Retail trusts the file, ours checks it once. */
class ScriptTable
{
public:
    static constexpr int32_t kNotFound = -1;

    ScriptTable(void) = default;

    /** @brief A file that is no table, or that points past its end, has no sheets. */
    explicit ScriptTable(std::span<const uint8_t> File) noexcept;

    /** @brief The four letters at the start. */
    static bool IsTable(std::span<const uint8_t> File) noexcept;

    bool IsValid(void) const noexcept { return !m_File.empty(); }
    std::span<const ScriptSheet> GetSheets(void) const noexcept { return m_Sheets; }
    std::span<const ScriptArea> GetAreas(void) const noexcept { return m_Areas; }

    /** @brief A place by its name, or null: the groups of enemies ask so. 0x14042A6E0 and 0x14042A640 (read). */
    const ScriptArea* FindArea(std::string_view Name) const noexcept;

    /** @brief A sheet's number, or kNotFound. 0x14042A9C0 (read). */
    int32_t FindSheet(std::string_view Name) const noexcept;

    /** @brief 0 for a sheet that is not there. 0x14042A870 (read). */
    int32_t GetRowCount(int32_t Sheet) const noexcept;

    /** @brief The cell's value as it is, whatever its kind; 0 for one that is not there. 0x14042A820 (read). */
    int32_t GetInt(int32_t Sheet, int32_t Row, int32_t Column) const noexcept;

    /** @brief Whether nothing was written there, or it is not there. 0x14042A770 (read) answers the kind of the cell. */
    bool IsEmpty(int32_t Sheet, int32_t Row, int32_t Column) const noexcept;

    /** @brief The same bits as a float. 0x14042A7D0 (read). */
    float GetFloat(int32_t Sheet, int32_t Row, int32_t Column) const noexcept;

    /** @brief Empty for a cell that is no text. Ours. */
    std::string_view GetText(int32_t Sheet, int32_t Row, int32_t Column) const noexcept;

    /**
     * @brief The point with a number: where somebody enters the map or stands in it. From the sheet "point": in column 1 the number, in 2
     * to 4 the place, in 5 the degrees to the left. 0x14041E0F0 (read), which asks both of a map's tables.
     */
    bool FindPoint(int32_t Number, tp::K_MATH::CMatrix& Point) const noexcept;

private:
    const ScriptCell* FindCell(int32_t Sheet, int32_t Row, int32_t Column) const noexcept;

    std::span<const uint8_t> m_File;
    std::span<const ScriptArea> m_Areas;
    std::span<const ScriptSheet> m_Sheets;
};
