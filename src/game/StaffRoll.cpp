#include "game/StaffRoll.h"

#include <algorithm>
#include <cmath>
#include <span>
#include <utility>

std::vector<std::string> StaffRoll::MakeRows(const StaffRollEnumArrayParam& All, const ExclusionStaffListParam& LeftOut, List Which)
{
    const auto GetText = [](const tp::fnd::RelPtr<char>& Text) { return std::string(Text.Get() != nullptr ? Text.Get() : ""); };
    const ExclusionStaffListParam::List& Out = LeftOut.m_Lists[static_cast<size_t>(Which)];
    const std::span<const int32_t> OutRows(Out.m_Rows.Get(), Out.m_Rows.Get() != nullptr ? Out.m_Count : 0);
    std::vector<std::string> Rows;

    for (uint32_t Index = 0; Index < All.m_Count; ++Index)
    {
        if (std::ranges::find(OutRows, static_cast<int32_t>(Index)) != OutRows.end())
        {
            continue;
        }

        const StaffRollEnumArrayParam::Row& Row = All.m_Rows.Get()[Index];
        const std::string First = GetText(Row.m_First);
        const std::string Second = GetText(Row.m_Second);
        std::string Text = GetText(Row.m_Text);

        if (!First.empty() || !Second.empty())
        {
            Text += " (" + First + (!First.empty() && !Second.empty() ? ", " : "") + Second + ")";
        }

        Rows.push_back(std::move(Text));
    }

    return Rows;
}

std::vector<std::string> StaffRoll::MakeRows(const OriginalStaffRollArrayParam& All)
{
    std::vector<std::string> Rows;

    for (const tp::fnd::RelPtr<char>& Text : std::span(All.m_Rows.Get(), All.m_Count))
    {
        Rows.emplace_back(Text.Get() != nullptr ? Text.Get() : "");
    }

    return Rows;
}

void StaffRoll::Begin(std::vector<std::string> Rows, float RowHeight, size_t Places, float Seconds)
{
    m_Rows = std::move(Rows);
    m_RowHeight = RowHeight;
    m_Places = Places;
    m_Seconds = 0.0;
    m_bHasBegun = false;

    const float Way = static_cast<float>(m_Rows.size()) * RowHeight + kPictureHeight;
    m_Speed = Seconds > 0.0f ? Way / Seconds : Way;
}

void StaffRoll::Update(float DeltaSeconds) noexcept { m_Seconds += std::exchange(m_bHasBegun, true) ? DeltaSeconds : 0.0f; }

bool StaffRoll::IsOver(void) const noexcept
{
    static constexpr float kAfterLast = 0.5f; // of a row, for the places are of the middle of each

    return m_Seconds >= m_Longest || GetWay() > kPictureHeight + (static_cast<float>(m_Rows.size()) + kAfterLast) * m_RowHeight;
}

std::optional<StaffRoll::Shown> StaffRoll::GetShown(size_t Place) const noexcept
{
    static constexpr float kHalf = 0.5f;

    if (m_Places == 0 || m_RowHeight <= 0.0f || Place >= m_Places)
    {
        return std::nullopt;
    }

    // A row has gone when its middle is a whole row above the picture. The first that has not, and who has this place from there on.
    const float Gone = (GetWay() - kPictureHeight) / m_RowHeight - kHalf - 1.0f;
    const size_t First = Gone > 0.0f ? static_cast<size_t>(std::ceil(Gone)) : 0;
    const size_t Row = First + (Place + m_Places - First % m_Places) % m_Places;

    if (Row >= m_Rows.size())
    {
        return std::nullopt;
    }

    return Shown{ Row, kPictureHeight + (static_cast<float>(Row) + kHalf) * m_RowHeight - GetWay() };
}
