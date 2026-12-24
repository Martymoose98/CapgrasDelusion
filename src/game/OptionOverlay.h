#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "game/ButtonSelectionController.h"
#include "game/GameSaveDataManager.h"
#include "game/MenuInput.h"

class OptionView;

/** @brief A size that the window can have. */
struct OptionWindowSize
{
    uint32_t m_Width = 0;
    uint32_t m_Height = 0;

    bool operator==(const OptionWindowSize&) const = default;
};

/** @brief A row of the small list that lies over a page: a size of the window, or what a button can be for. */
struct OptionDialogRow
{
    int32_t m_NameText = -1;
    OptionWindowSize m_Size; // for one without a text
    bool m_bIsMarked = false;
    bool m_bIsGrey = false;
};

/** @brief What the options' menu can lay over its list; while it is there the list gets no buttons. Ours: retail has a flag for each. */
class OptionOverlay
{
public:
    enum class Result : uint32_t
    {
        Open,
        Closed,
        Store, // the page counts from now on and is saved, and then this is closed
    };

    virtual ~OptionOverlay(void) = default;

    /** @brief Not called while a window with a question is open. */
    virtual Result Update(const MenuInput& Input, float DeltaSeconds) = 0;
};

/** @brief How bright the picture is: one sees it at once. 0x140497E80 and 0x14049A7A0 (read). */
class OptionBrightness final : public OptionOverlay
{
public:
    /** @param Copy the settings as the menu has them */
    OptionBrightness(OptionView& View, SystemSaveData& Copy);

    Result Update(const MenuInput& Input, float DeltaSeconds) override;

private:
    OptionView& m_View;
    SystemSaveData& m_Copy;
};

/** @brief The small list and its cursor. 0x14048F5C0 and 0x14048EFC0 (read). */
class OptionDialog
{
public:
    static constexpr int32_t kShownRows = 8; // at a time, in the picture

    void Open(OptionView& View, std::vector<OptionDialogRow> Rows, int32_t Chosen);

    /** @return whether a row was chosen for good */
    bool Update(OptionView& View, const MenuInput& Input, float DeltaSeconds);
    void Close(OptionView& View);

    bool IsOpen(void) const noexcept { return !m_Rows.empty(); }
    int32_t GetChosen(void) const noexcept { return m_Selection.GetSelection(); }
    const std::vector<OptionDialogRow>& GetRows(void) const noexcept { return m_Rows; }

private:
    std::vector<OptionDialogRow> m_Rows;
    int32_t m_FirstRow = 0;
    ButtonSelectionController m_Selection;
};

/** @brief The sizes that the window can have. 0x14049A600 (read). */
class OptionWindowSizes final : public OptionOverlay
{
public:
    OptionWindowSizes(OptionView& View, SystemSaveData& Copy);

    Result Update(const MenuInput& Input, float DeltaSeconds) override;

private:
    OptionView& m_View;
    SystemSaveData& m_Copy;
    OptionDialog m_Dialog;
};

/** @brief The page with a picture of the pad: three columns of buttons, and what each is for. */
struct OptionPadPage
{
    static constexpr size_t kColumns = 3;
    static constexpr size_t kRows = 7;

    struct Row
    {
        int32_t m_Button = -1; // by the numbers of the settings; -1 for a row that is a text alone
        int32_t m_Text = -1;   // -1 for a button that is for nothing
        bool m_bIsShown = false;
    };

    int32_t m_Layout = 0; // SystemSaveData::m_PadLayout; 7 is the player's own
    std::array<std::array<Row, kRows>, kColumns> m_Columns = {};
    int32_t m_Column = -1; // where the cursor is; -1 for nowhere
    int32_t m_Row = -1;
};

/** @brief The names of the seven ways to hold a pad that the game comes with. 0x140488510 (read). */
int32_t GetPadLayoutName(int32_t Layout) noexcept;

/** @brief One after the other the ways to hold a pad that the game comes with. 0x140484170 and 0x140485270 (read). */
class OptionPadLayouts final : public OptionOverlay
{
public:
    OptionPadLayouts(OptionView& View, SystemSaveData& Copy, int32_t Layout);

    Result Update(const MenuInput& Input, float DeltaSeconds) override;

private:
    void Show(void);

    OptionView& m_View;
    SystemSaveData& m_Copy;
    int32_t m_Layout; // +0x81D8
    bool m_bAsks = false;
};

/**
 * @brief The player's own buttons. 0x140483700 and 0x140484800, the list of what they can be for 0x140483F50 and 0x140485050 (read). That
 * list has one line more than retail's, the last one: changing over to Kaine.
 */
class OptionPadButtons final : public OptionOverlay
{
public:
    OptionPadButtons(OptionView& View, SystemSaveData& Copy);

    Result Update(const MenuInput& Input, float DeltaSeconds) override;

private:
    /** @brief What the window that is open is about. */
    enum class Question : uint32_t
    {
        None,
        Taken,    // the action has a button already
        Defaults,
        Save,
        SaveAndLeave,
        SaveAndLeaveWithGaps, // the same, while something has no button
        GoOn,                 // whether to stay on the page
    };

    Result Answer(void);
    void Move(const MenuInput& Input, float DeltaSeconds);
    void Assign(void);
    void AskToSave(bool Leaves);
    void Show(void);

    OptionView& m_View;
    SystemSaveData& m_Copy;
    OptionPadPage m_Page;
    std::array<ButtonSelectionController, OptionPadPage::kColumns> m_Selections;
    OptionDialog m_Dialog;
    Question m_Question = Question::None;
};

/** @brief The rows of the page with the keys. 0x140494A70 (read) has which is for what. @return null behind the last of the 26 */
uint8_t* FindOptionKey(SystemSaveData& Settings, size_t Row) noexcept;
static constexpr size_t kOptionKeyCount = 26;

/** @brief Ours, below them: the key that changes over to Kaine, which has a place of its own in the settings. */
static constexpr size_t kSwitchKeyRow = kOptionKeyCount;
static constexpr size_t kOptionKeyRows = kOptionKeyCount + 1;

/** @brief The key of any of these rows; InputBindings::kNothing for none. */
uint8_t GetOptionKey(const SystemSaveData& Settings, size_t Row) noexcept;
void PutOptionKey(SystemSaveData& Settings, size_t Row, uint8_t Key) noexcept;

/** @brief Whether two rows have the same key; so the page cannot be saved. 0x140482210 (read). */
bool HasOptionKeyTwice(const SystemSaveData& Settings) noexcept;

/** @brief Waits for a key. 0x1404834D0 (read). */
class OptionKeyQuestion final : public OptionOverlay
{
public:
    OptionKeyQuestion(OptionView& View, SystemSaveData& Copy, size_t Row);

    Result Update(const MenuInput& Input, float DeltaSeconds) override;

private:
    OptionView& m_View;
    SystemSaveData& m_Copy;
    size_t m_Row;
};

/**
 * @brief The key that lies on another keyboard where this one does. 0x1400767F0 with 0x140076AC0, 0x1400768F0 and 0x140076CD0 (read).
 * @param From,To SystemSaveData::m_KeyboardLayout
 */
uint8_t MoveKeyToKeyboard(uint8_t Key, uint32_t From, uint32_t To) noexcept;
