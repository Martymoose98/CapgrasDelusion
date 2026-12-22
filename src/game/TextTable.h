#pragma once

#include <charconv>
#include <cstdint>
#include <string_view>

/**
 * @brief The text before the next End, which is taken off Rest together with it; all of Rest when there is none. The game's text files are
 * tables of this kind: a line for a row, tabs between the columns.
 */
std::string_view TakeTextUntil(std::string_view& Rest, std::string_view End);

/** @brief A row of a table of texts by number. */
struct TextRow
{
    int32_t m_Number = 0;
    std::string_view m_Columns; // those behind the number
};

/** @brief The next row that begins with a number, taken off Rest; false at the end of the table. */
bool TakeTextRow(std::string_view& Rest, TextRow& Row);

/** @brief The next column of a row, taken off Columns. */
std::string_view TakeTextColumn(std::string_view& Columns);

/** @brief A column as a number; Missing for an empty one and for anything else. */
template <typename Number>
Number ReadTextNumber(std::string_view Column, Number Missing) noexcept
{
    Number Value = Missing;
    std::from_chars(Column.data(), Column.data() + Column.size(), Value);

    return Value;
}

/** @brief How many characters a text has, which is UTF-8. */
size_t CountCharacters(std::string_view Text) noexcept;
