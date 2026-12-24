#include "game/ChapterMenu.h"

#include <algorithm>
#include <iterator>

#include "game/TitleMenu.h"

static constexpr float kRowHeight = 48.0f;
static constexpr float kRowsTop = 270.0f;

/** @brief The first chapter of the second half, and so the number of those before it. */
static int32_t GetFirstOfSecondHalf(void) noexcept
{
    const std::span<const Chapter> All = Chapters::GetAll();

    return static_cast<int32_t>(std::ranges::find(All, true, &Chapter::m_bIsSecondHalf) - All.begin());
}

static ChapterMenu::Box GetBox(float Left, float Width, int32_t Row) noexcept
{
    const float Top = kRowsTop + static_cast<float>(Row) * kRowHeight;

    return { Left, Top, Left + Width, Top + kRowHeight };
}

ChapterMenu::Box ChapterMenu::GetChapterBox(int32_t Number) noexcept
{
    static constexpr float kLefts[] = { 250.0f, 1010.0f };
    static constexpr float kWidth = 660.0f;

    const int32_t First = GetFirstOfSecondHalf();
    const bool IsSecond = Number >= First;

    return GetBox(kLefts[IsSecond ? 1 : 0], kWidth, IsSecond ? Number - First : Number);
}

ChapterMenu::Box ChapterMenu::GetTaskBox(int32_t Row) noexcept
{
    static constexpr float kLeft = 560.0f;
    static constexpr float kWidth = 800.0f;

    return GetBox(kLeft, kWidth, Row);
}

void ChapterMenu::Open(void) noexcept
{
    m_Page = Page::Chapters;
    m_UpDown.Reset();
}

ChapterMenu::TaskRow ChapterMenu::GetTaskRow(int32_t Row) const noexcept
{
    int32_t Seen = 0;

    for (int32_t Bit = 0; Bit < kStoryTaskCount; ++Bit)
    {
        const auto Task = static_cast<StoryTask>(1u << Bit);

        if (Task != GetChapter().m_Task && Seen++ == Row)
        {
            return { Task, (m_Done & Task) != 0, Chapters::Change(GetChapter(), m_Done, Task).has_value() };
        }
    }

    return { StoryTask_None, false, true };
}

int32_t ChapterMenu::GetRowCount(void) const noexcept
{
    return m_Page == Page::Chapters ? static_cast<int32_t>(Chapters::GetAll().size()) : kTaskRowCount;
}

int32_t ChapterMenu::FindRowAt(float X, float Y) const noexcept
{
    static constexpr float kWidth = 1920.0f;
    static constexpr float kHeight = 1080.0f;

    for (int32_t Row = 0; Row < GetRowCount(); ++Row)
    {
        const Box Place = m_Page == Page::Chapters ? GetChapterBox(Row) : GetTaskBox(Row);

        if (X * kWidth >= Place.m_Left && X * kWidth < Place.m_Right && Y * kHeight >= Place.m_Top && Y * kHeight < Place.m_Bottom)
        {
            return Row;
        }
    }

    return -1;
}

void ChapterMenu::MoveInChapters(int32_t Down, int32_t Right) noexcept
{
    const int32_t First = GetFirstOfSecondHalf();
    const int32_t Counts[] = { First, GetRowCount() - First };
    int32_t Column = m_Chapter >= First ? 1 : 0;
    int32_t Row = m_Chapter - Column * First;

    Row = (Row + Down + Counts[Column]) % Counts[Column];

    if (Right != 0)
    {
        Column = 1 - Column;
        Row = std::min(Row, Counts[Column] - 1);
    }

    m_Chapter = Column * First + Row;
}

ChapterMenu::Answer ChapterMenu::Decide(void)
{
    if (m_Page == Page::Chapters)
    {
        m_View.PlaySe(TitleSound::Decide);
        m_Done = Chapters::GetFewest(GetChapter());

        if (GetChapter().m_Task == StoryTask_None)
        {
            return Answer::Begin;
        }

        m_Page = Page::Tasks;
        m_TaskRow = kTaskRowCount - 1;

        return Answer::Pending;
    }

    const TaskRow Row = GetTaskRow(m_TaskRow);

    if (Row.m_Task == StoryTask_None)
    {
        m_View.PlaySe(TitleSound::Decide);
        return Answer::Begin;
    }

    m_View.PlaySe(Row.m_bCanChange ? TitleSound::Decide : TitleSound::Cancel);
    m_Done = Chapters::Change(GetChapter(), m_Done, Row.m_Task).value_or(m_Done);

    return Answer::Pending;
}

ChapterMenu::Answer ChapterMenu::Update(const MenuInput& Input, float DeltaSeconds)
{
    if (!Input.m_bIsActive)
    {
        return Answer::Pending;
    }

    const int32_t Before = GetSelection();
    const uint32_t Up = Input.m_PadUp | Input.m_StickUp | Input.m_KeyUp | Input.m_KeyForward;
    const uint32_t Down = Input.m_PadDown | Input.m_StickDown | Input.m_KeyDown | Input.m_KeyBack;
    const int32_t Step = m_UpDown.FindStep(Up, Down, DeltaSeconds);
    const int32_t Under = Input.m_bHasMouseMoved ? FindRowAt(Input.m_MouseX, Input.m_MouseY) : -1;

    if (m_Page == Page::Chapters)
    {
        MoveInChapters(Step, Input.IsLeftPressed() || Input.IsRightPressed() ? 1 : 0);
        m_Chapter = Under >= 0 ? Under : m_Chapter;
    }
    else
    {
        m_TaskRow = Under >= 0 ? Under : (m_TaskRow + Step + kTaskRowCount) % kTaskRowCount;
    }

    if (GetSelection() != Before)
    {
        m_View.PlaySe(TitleSound::Cursor);
    }

    if (Input.IsDecidePressed() || (Input.IsClicked() && FindRowAt(Input.m_MouseX, Input.m_MouseY) == GetSelection()))
    {
        return Decide();
    }

    if (Input.IsCancelPressed())
    {
        m_View.PlaySe(TitleSound::Cancel);

        if (m_Page == Page::Chapters)
        {
            return Answer::Back;
        }

        m_Page = Page::Chapters;
    }

    return Answer::Pending;
}
