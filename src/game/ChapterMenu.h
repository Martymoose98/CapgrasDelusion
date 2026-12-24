#pragma once

#include <array>
#include <cstdint>

#include "game/Chapters.h"
#include "game/MenuInput.h"
#include "game/MenuRepeat.h"

class TitleMenuView;

/**
 * @brief The choice of a chapter, over the title: two columns, one for each half of the story, and before a task of the second half a page
 * with those that can be done already. Ours, without its picture, which TitleScreen draws.
 */
class ChapterMenu
{
public:
    enum class Page : uint8_t
    {
        Chapters,
        Tasks,
    };

    enum class Answer : uint8_t
    {
        Pending,
        Begin,
        Back, // to the title's menu
    };

    /** @brief A row of the page with the tasks. */
    struct TaskRow
    {
        StoryTask m_Task; // or none for the last row, with which the chapter begins
        bool m_bIsDone;
        bool m_bCanChange;
    };

    /** @brief Where a row is on the canvas of 1920 x 1080. */
    struct Box
    {
        float m_Left;
        float m_Top;
        float m_Right;
        float m_Bottom;
    };

    static constexpr int32_t kTaskRowCount = kStoryTaskCount; // the chapter's own task has none, but there is the row to begin

    explicit ChapterMenu(TitleMenuView& View) noexcept : m_View(View) {}

    /** @brief The list of the chapters, at the one that was chosen last. */
    void Open(void) noexcept;

    Answer Update(const MenuInput& Input, float DeltaSeconds);

    Page GetPage(void) const noexcept { return m_Page; }

    /** @brief The row that is chosen: a chapter's number from 0, or a row of the tasks. */
    int32_t GetSelection(void) const noexcept { return m_Page == Page::Chapters ? m_Chapter : m_TaskRow; }

    const Chapter& GetChapter(void) const noexcept { return Chapters::GetAll()[static_cast<size_t>(m_Chapter)]; }
    int32_t GetChapterNumber(void) const noexcept { return m_Chapter; }

    /** @brief The tasks that are done before it. */
    StoryTasks GetDone(void) const noexcept { return m_Done; }

    TaskRow GetTaskRow(int32_t Row) const noexcept;

    static Box GetChapterBox(int32_t Number) noexcept;
    static Box GetTaskBox(int32_t Row) noexcept;

private:
    int32_t GetRowCount(void) const noexcept;
    int32_t FindRowAt(float X, float Y) const noexcept;
    void MoveInChapters(int32_t Down, int32_t Right) noexcept;
    Answer Decide(void);

    TitleMenuView& m_View;
    MenuRepeat m_UpDown;
    Page m_Page = Page::Chapters;
    int32_t m_Chapter = 0;
    int32_t m_TaskRow = 0;
    StoryTasks m_Done = StoryTask_None;
};
