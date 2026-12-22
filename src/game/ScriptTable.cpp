#include "game/ScriptTable.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <numbers>
#include <cfloat>

#include "capgras/ByteRange.h"

using tp::K_MATH::CVector;

static float Dot(const CVector& Left, const CVector& Right) noexcept
{
    return Left.m_X * Right.m_X + Left.m_Y * Right.m_Y + Left.m_Z * Right.m_Z;
}

static CVector Cross(const CVector& Left, const CVector& Right) noexcept
{
    return { Left.m_Y * Right.m_Z - Left.m_Z * Right.m_Y, Left.m_Z * Right.m_X - Left.m_X * Right.m_Z,
             Left.m_X * Right.m_Y - Left.m_Y * Right.m_X };
}

/** @brief Whether every cell of the sheet is inside the file, and every text ends in it. */
static bool IsIntact(std::span<const uint8_t> File, const ScriptSheet& Sheet) noexcept
{
    const capgras::ByteRange Bytes(File.data(), File.size());
    const auto* const pCells = reinterpret_cast<const ScriptCell*>(File.data() + Sheet.m_CellsOffset);
    const uint64_t CellCount = static_cast<uint64_t>(Sheet.m_RowCount) * Sheet.m_ColumnCount;

    if (CellCount > UINT32_MAX || !Bytes.ContainsArray(pCells, static_cast<uint32_t>(CellCount)))
    {
        return false;
    }

    return std::all_of(
        pCells, pCells + CellCount, [&](const ScriptCell& Cell)
        { return Cell.m_Kind != ScriptCell::Kind::Text || Bytes.ContainsText(reinterpret_cast<const char*>(File.data()) + Cell.m_Value); });
}

/**
 * @brief The gate is a rectangle: from one end of the line to the other, and as far to both sides of it as its height says. Retail makes
 * two triangles of it and asks the older engine's collision whether the way goes through one of them.
 */
static bool IsLineCrossed(const ScriptArea& Area, const CVector& Now, const CVector& Before) noexcept
{
    static constexpr float kEndlessHeight = 1000.0f; // 0x140D4F0C0
    static constexpr CVector kUp = { 0.0f, 1.0f, 0.0f };

    const CVector End = { Area.m_Unknown0C, Area.m_HalfWidth, Area.m_HalfHeight };
    const CVector Along = End - Area.m_Center;
    const float Length = tp::K_MATH::GetLength(Along);

    if (Length == 0.0f)
    {
        return false;
    }

    const CVector Direction = Along * (1.0f / Length);
    const CVector Side = Cross(Direction, kUp);
    const float SideLength = tp::K_MATH::GetLength(Side);

    if (SideLength == 0.0f)
    {
        return false;
    }

    const bool LiesFlat = Area.m_Angle != 0.0f;
    const CVector Normal = LiesFlat ? kUp : Side * (1.0f / SideLength);
    const CVector Across = LiesFlat ? Side * (1.0f / SideLength) : kUp;
    const float HalfWidth = (Area.m_Flags & ScriptArea::kHeightCounts) != 0 ? Area.m_HalfDepth : kEndlessHeight;

    const float DistanceNow = Dot(Now - Area.m_Center, Normal);
    const float DistanceBefore = Dot(Before - Area.m_Center, Normal);

    if (DistanceNow * DistanceBefore > 0.0f || DistanceNow == DistanceBefore)
    {
        return false;
    }

    const CVector Hit = tp::K_MATH::Lerp(Before, Now, DistanceBefore / (DistanceBefore - DistanceNow)) - Area.m_Center;
    const float AlongHit = Dot(Hit, Direction);

    return AlongHit >= 0.0f && AlongHit <= Length && fabsf(Dot(Hit, Across)) <= HalfWidth;
}

bool ScriptArea::IsReached(const CVector& Now, const CVector& Before) const noexcept
{
    const CVector Offset = Now - m_Center;
    const bool HeightCounts = (m_Flags & kHeightCounts) != 0;
    const bool IsAtHeight = !HeightCounts || fabsf(Offset.m_Y) <= m_HalfHeight;
    const float Flat = Offset.m_X * Offset.m_X + Offset.m_Z * Offset.m_Z;

    switch (GetShape())
    {
    case Shape::Box:
    {
        const float Sine = sinf(m_Angle);
        const float Cosine = cosf(m_Angle);

        return fabsf(Cosine * Offset.m_X - Sine * Offset.m_Z) <= m_HalfWidth &&
               fabsf(Cosine * Offset.m_Z + Sine * Offset.m_X) <= m_HalfDepth && IsAtHeight;
    }

    case Shape::Ball:
        return Flat + (HeightCounts ? Offset.m_Y * Offset.m_Y : 0.0f) <= m_HalfWidth * m_HalfWidth;

    case Shape::Cylinder:
        return Flat <= m_HalfWidth * m_HalfWidth && IsAtHeight;

    case Shape::Line:
        return IsLineCrossed(*this, Now, Before);

    default:
        return false;
    }
}

float ScriptArea::GetWayToEdge(const CVector& Direction) const noexcept
{
    if (GetShape() != Shape::Box)
    {
        return m_HalfWidth;
    }

    const float Sine = sinf(m_Angle);
    const float Cosine = cosf(m_Angle);
    const float Across = fabsf(Cosine * Direction.m_X - Sine * Direction.m_Z);
    const float Along = fabsf(Cosine * Direction.m_Z + Sine * Direction.m_X);

    return std::min(Across > 0.0f ? m_HalfWidth / Across : FLT_MAX, Along > 0.0f ? m_HalfDepth / Along : FLT_MAX);
}

bool ScriptTable::IsTable(std::span<const uint8_t> File) noexcept
{
    return File.size() >= sizeof(ScriptTableHeader) &&
           memcmp(File.data(), ScriptTableHeader::kMagic, sizeof(ScriptTableHeader::kMagic)) == 0;
}

ScriptTable::ScriptTable(std::span<const uint8_t> File) noexcept
{
    if (!IsTable(File))
    {
        return;
    }

    const auto& Header = *reinterpret_cast<const ScriptTableHeader*>(File.data());
    const auto* const pAreas = reinterpret_cast<const ScriptArea*>(File.data() + Header.m_AreasOffset);
    const auto* const pSheets = reinterpret_cast<const ScriptSheet*>(File.data() + Header.m_SheetsOffset);
    const capgras::ByteRange Bytes(File.data(), File.size());

    if (!Bytes.ContainsArray(pAreas, Header.m_AreaCount) || !Bytes.ContainsArray(pSheets, Header.m_SheetCount))
    {
        return;
    }

    const std::span<const ScriptSheet> Sheets(pSheets, Header.m_SheetCount);

    if (std::all_of(Sheets.begin(), Sheets.end(), [File](const ScriptSheet& Sheet) { return IsIntact(File, Sheet); }))
    {
        m_File = File;
        m_Areas = { pAreas, Header.m_AreaCount };
        m_Sheets = Sheets;
    }
}

const ScriptArea* ScriptTable::FindArea(std::string_view Name) const noexcept
{
    const auto Found = std::find_if(m_Areas.begin(), m_Areas.end(), [Name](const ScriptArea& Area)
                                    { return std::string_view(Area.m_Name, strnlen(Area.m_Name, sizeof(Area.m_Name))) == Name; });

    return Found != m_Areas.end() ? &*Found : nullptr;
}

int32_t ScriptTable::FindSheet(std::string_view Name) const noexcept
{
    const auto Found = std::find_if(m_Sheets.begin(), m_Sheets.end(), [Name](const ScriptSheet& Sheet)
                                    { return std::string_view(Sheet.m_Name, strnlen(Sheet.m_Name, sizeof(Sheet.m_Name))) == Name; });

    return Found != m_Sheets.end() ? static_cast<int32_t>(Found - m_Sheets.begin()) : kNotFound;
}

int32_t ScriptTable::GetRowCount(int32_t Sheet) const noexcept
{
    return Sheet >= 0 && static_cast<size_t>(Sheet) < m_Sheets.size() ? static_cast<int32_t>(m_Sheets[Sheet].m_RowCount) : 0;
}

const ScriptCell* ScriptTable::FindCell(int32_t Sheet, int32_t Row, int32_t Column) const noexcept
{
    if (Row < 0 || Row >= GetRowCount(Sheet) || Column < 0 || static_cast<uint32_t>(Column) >= m_Sheets[Sheet].m_ColumnCount)
    {
        return nullptr;
    }

    const auto* const pCells = reinterpret_cast<const ScriptCell*>(m_File.data() + m_Sheets[Sheet].m_CellsOffset);

    return &pCells[static_cast<size_t>(Row) * m_Sheets[Sheet].m_ColumnCount + Column];
}

int32_t ScriptTable::GetInt(int32_t Sheet, int32_t Row, int32_t Column) const noexcept
{
    const ScriptCell* const pCell = FindCell(Sheet, Row, Column);

    return pCell != nullptr ? static_cast<int32_t>(pCell->m_Value) : 0;
}

bool ScriptTable::IsEmpty(int32_t Sheet, int32_t Row, int32_t Column) const noexcept
{
    const ScriptCell* const pCell = FindCell(Sheet, Row, Column);

    return pCell == nullptr || pCell->m_Kind == ScriptCell::Kind::Empty;
}

float ScriptTable::GetFloat(int32_t Sheet, int32_t Row, int32_t Column) const noexcept
{
    return std::bit_cast<float>(GetInt(Sheet, Row, Column));
}

std::string_view ScriptTable::GetText(int32_t Sheet, int32_t Row, int32_t Column) const noexcept
{
    const ScriptCell* const pCell = FindCell(Sheet, Row, Column);

    return pCell != nullptr && pCell->m_Kind == ScriptCell::Kind::Text ? reinterpret_cast<const char*>(m_File.data() + pCell->m_Value)
                                                                       : std::string_view();
}

bool ScriptTable::FindPoint(int32_t Number, tp::K_MATH::CMatrix& Point) const noexcept
{
    static constexpr int32_t kNumberColumn = 1;
    static constexpr int32_t kPlaceColumn = 2; // and the two behind it
    static constexpr int32_t kAngleColumn = 5;
    static constexpr float kPi = std::numbers::pi_v<float>;
    static constexpr float kHalfTurnDegrees = 180.0f;

    const int32_t Sheet = FindSheet("point");

    for (int32_t Row = 0; Row < GetRowCount(Sheet); ++Row)
    {
        if (GetInt(Sheet, Row, kNumberColumn) != Number)
        {
            continue;
        }

        Point = tp::K_MATH::MakeRotationY(fmodf(GetFloat(Sheet, Row, kAngleColumn) * kPi / kHalfTurnDegrees, 2.0f * kPi));
        Point.SetColumn(tp::K_MATH::kTranslationColumn, { GetFloat(Sheet, Row, kPlaceColumn), GetFloat(Sheet, Row, kPlaceColumn + 1),
                                                          GetFloat(Sheet, Row, kPlaceColumn + 2) });

        return true;
    }

    return false;
}
