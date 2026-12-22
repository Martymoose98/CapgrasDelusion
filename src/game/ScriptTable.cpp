#include "game/ScriptTable.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <numbers>

#include "capgras/ByteRange.h"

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
    const auto* const pSheets = reinterpret_cast<const ScriptSheet*>(File.data() + Header.m_SheetsOffset);

    if (!capgras::ByteRange(File.data(), File.size()).ContainsArray(pSheets, Header.m_SheetCount))
    {
        return;
    }

    const std::span<const ScriptSheet> Sheets(pSheets, Header.m_SheetCount);

    if (std::all_of(Sheets.begin(), Sheets.end(), [File](const ScriptSheet& Sheet) { return IsIntact(File, Sheet); }))
    {
        m_File = File;
        m_Sheets = Sheets;
    }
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
