#include "game/TextTable.h"

#include <charconv>

static constexpr std::string_view kLineEnd = "\r\n";
static constexpr std::string_view kColumnEnd = "\t";

std::string_view TakeTextUntil(std::string_view& Rest, std::string_view End)
{
    const size_t Position = Rest.find(End);
    const std::string_view Taken = Rest.substr(0, Position);
    Rest.remove_prefix(Position != std::string_view::npos ? Position + End.size() : Rest.size());

    return Taken;
}

bool TakeTextRow(std::string_view& Rest, TextRow& Row)
{
    while (!Rest.empty())
    {
        Row.m_Columns = TakeTextUntil(Rest, kLineEnd);
        const std::string_view Number = TakeTextColumn(Row.m_Columns);

        // Retail also knows numbers with 0x; the title's files have none.
        if (std::from_chars(Number.data(), Number.data() + Number.size(), Row.m_Number).ec == std::errc())
        {
            return true;
        }
    }

    return false;
}

std::string_view TakeTextColumn(std::string_view& Columns)
{
    return TakeTextUntil(Columns, kColumnEnd);
}
