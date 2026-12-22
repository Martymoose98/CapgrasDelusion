#include "game/EnemyGroups.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>

#include "capgras/Log.h"
#include "game/ScriptTable.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;

// "enemy_group"
static constexpr int32_t kGroupColumn = 0;
static constexpr int32_t kAreaColumn = 1;
static constexpr int32_t kMoveAreaColumn = 2; // may be empty
static constexpr int32_t kEnemyColumn = 3;
static constexpr int32_t kCountColumn = 4; // a text
static constexpr int32_t kFormationColumn = 5;
static constexpr int32_t kAngleColumn = 6;

// "enemy" and "enemy_base"
static constexpr int32_t kNumberColumn = 0;
static constexpr int32_t kNameColumn = 1;
static constexpr int32_t kBaseNameColumn = 0;

static bool IsSameName(std::string_view Left, std::string_view Right) noexcept
{
    return std::equal(Left.begin(), Left.end(), Right.begin(), Right.end(), [](unsigned char First, unsigned char Second)
                      { return tolower(First) == tolower(Second); });
}

/** @brief Whether the map has an enemy with this number, and the game one with its name. 0x1404250F0 (read). */
static bool IsKnown(const ScriptTable& Map, const ScriptTable& Game, int32_t Enemy) noexcept
{
    const int32_t Sheet = Map.FindSheet("enemy");
    const int32_t BaseSheet = Game.FindSheet("enemy_base");

    for (int32_t Row = 0; Row < Map.GetRowCount(Sheet); ++Row)
    {
        if (Map.GetInt(Sheet, Row, kNumberColumn) != Enemy)
        {
            continue;
        }

        for (int32_t Base = 0; Base < Game.GetRowCount(BaseSheet); ++Base)
        {
            if (IsSameName(Game.GetText(BaseSheet, Base, kBaseNameColumn), Map.GetText(Sheet, Row, kNameColumn)))
            {
                return true;
            }
        }
    }

    return false;
}

std::vector<EnemyGroupRow> EnemyGroups::Find(const ScriptTable& Map, const ScriptTable& Game, int32_t Group)
{
    std::vector<EnemyGroupRow> Rows;
    const int32_t Sheet = Map.FindSheet("enemy_group");

    for (int32_t Row = 0; Row < Map.GetRowCount(Sheet); ++Row)
    {
        if (Map.GetInt(Sheet, Row, kGroupColumn) != Group)
        {
            continue;
        }

        const std::string_view AreaName = Map.GetText(Sheet, Row, kAreaColumn);
        EnemyGroupRow New;
        New.m_Enemy = Map.GetInt(Sheet, Row, kEnemyColumn);
        New.m_pArea = Map.FindArea(AreaName);

        if (New.m_pArea == nullptr)
        {
            // Retail looks among the points too; no table of the game has one here.
            capgras::Log("enemy group %d has no place \"%s\"", Group, std::string(AreaName).c_str());
            continue;
        }

        if (!IsKnown(Map, Game, New.m_Enemy))
        {
            continue;
        }

        if (Map.GetInt(Sheet, Row, kFormationColumn) != 0)
        {
            capgras::NotBuilt(0x140423EB0, "enemies in lines, squares and rings");
        }

        const std::string_view Count = Map.GetText(Sheet, Row, kCountColumn);
        std::from_chars(Count.data(), Count.data() + Count.size(), New.m_Count);
        New.m_Angle = Map.GetFloat(Sheet, Row, kAngleColumn) * kRadiansPerDegree;

        if (const ScriptArea* const pMoveArea = Map.FindArea(Map.GetText(Sheet, Row, kMoveAreaColumn)))
        {
            New.m_MoveArea = pMoveArea->m_Number;
        }

        Rows.push_back(New);
    }

    return Rows;
}

/** @brief One of the numbers below Count, as retail draws it: the last one comes up only with the highest number of all. */
static size_t DrawIndex(size_t Count)
{
    static_assert(RAND_MAX == 0x7FFF); // 0x1409542A4 is the C runtime's own

    return static_cast<size_t>(static_cast<float>(rand()) * static_cast<float>(Count - 1) / static_cast<float>(RAND_MAX));
}

std::vector<CVector> EnemyGroups::DrawPlaces(const ScriptArea& Area, int32_t Count)
{
    static constexpr int32_t kCellsForEach = 4;
    static constexpr int32_t kSwapsPerCell = 4;
    static constexpr float kMiddle = 0.5f;

    if (Count <= 0)
    {
        return {};
    }

    if (Count == 1)
    {
        return { Area.m_Center };
    }

    const ScriptArea::Shape Shape = Area.GetShape();

    if (Shape == ScriptArea::Shape::Line)
    {
        capgras::NotBuilt(0x140423EB0, "enemies between two points"); // retail leaves their places unwritten; no table has one
        return std::vector<CVector>(static_cast<size_t>(Count), Area.m_Center);
    }

    const float HalfWidth = Area.m_HalfWidth;
    const float HalfDepth = Shape == ScriptArea::Shape::Box ? Area.m_HalfDepth : Area.m_HalfWidth;

    // The longer side of the cells is halved until there are enough of them.
    float CellWidth = 2.0f * HalfWidth;
    float CellDepth = 2.0f * HalfDepth;
    int32_t Columns = 1;
    int32_t Lines = 1;

    while (Columns * Lines < kCellsForEach * Count)
    {
        if (CellWidth >= CellDepth)
        {
            CellWidth /= 2.0f;
            Columns *= 2;
        }
        else
        {
            CellDepth /= 2.0f;
            Lines *= 2;
        }
    }

    std::vector<std::pair<int32_t, int32_t>> Cells;

    for (int32_t Column = 0; Column < Columns; ++Column)
    {
        for (int32_t Line = 0; Line < Lines; ++Line)
        {
            Cells.emplace_back(Column, Line);
        }
    }

    for (size_t Left = Cells.size() * kSwapsPerCell; Left > 0; --Left)
    {
        const size_t First = DrawIndex(Cells.size());
        const size_t Second = DrawIndex(Cells.size());
        std::swap(Cells[First], Cells[Second]);
    }

    // A box can be turned, and a box and a cylinder begin at their floor.
    const float Height = Shape == ScriptArea::Shape::Ball ? 0.0f : -Area.m_HalfHeight;
    const float Sine = Shape == ScriptArea::Shape::Box ? sinf(Area.m_Angle) : 0.0f;
    const float Cosine = Shape == ScriptArea::Shape::Box ? cosf(Area.m_Angle) : 1.0f;
    std::vector<CVector> Places;

    for (const auto& [Column, Line] : Cells)
    {
        const float X = (static_cast<float>(Column) + kMiddle) * CellWidth - HalfWidth;
        const float Z = (static_cast<float>(Line) + kMiddle) * CellDepth - HalfDepth;

        if (Shape != ScriptArea::Shape::Box && X * X + Z * Z > HalfWidth * HalfWidth)
        {
            continue;
        }

        Places.push_back(Area.m_Center + CVector{ Cosine * X + Sine * Z, Height, Cosine * Z - Sine * X });

        if (Places.size() == static_cast<size_t>(Count))
        {
            break;
        }
    }

    return Places;
}

std::vector<EnemyPlace> EnemyGroups::Spread(const std::vector<EnemyGroupRow>& Rows)
{
    std::vector<EnemyPlace> Result;

    for (size_t First = 0; First < Rows.size();)
    {
        size_t End = First;
        int32_t Total = 0;

        for (; End < Rows.size() && Rows[End].m_pArea == Rows[First].m_pArea; ++End)
        {
            Total += Rows[End].m_Count;
        }

        const std::vector<CVector> Places = DrawPlaces(*Rows[First].m_pArea, Total);
        size_t Next = 0;

        for (; First < End; ++First)
        {
            const EnemyGroupRow& Row = Rows[First];

            for (int32_t Index = 0; Index < Row.m_Count && Next < Places.size(); ++Index)
            {
                EnemyPlace New;
                New.m_Enemy = Row.m_Enemy;
                New.m_MoveArea = Row.m_MoveArea;
                New.m_Place = tp::K_MATH::MakeRotationY(Row.m_Angle);
                New.m_Place.SetColumn(tp::K_MATH::kTranslationColumn, Places[Next++]);
                New.m_Turn = static_cast<float>(Index + 1) / static_cast<float>(Row.m_Count);
                Result.push_back(New);
            }
        }
    }

    return Result;
}
