#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "game/ButtonSelectionController.h"
#include "game/GameSaveDataManager.h"
#include "game/MenuInput.h"
#include "game/OptionList.h"
#include "game/OptionSettings.h"

/** @brief Its sounds, by the numbers of 0x1403CAA30. */
enum class OptionSound : uint32_t
{
    Decide = 2,
    Cursor = 5,
    Change = 6,
    Back = 7,
    Refused = 8,
    TurnPage = 10,
    Open = 13,
    Close = 14,
};

/** @brief A row as it is to be shown. */
struct OptionRow
{
    OptionSettingItemListParam::Kind m_Kind = OptionSettingItemListParam::Kind::Space;
    int32_t m_NameText = -1;
    int32_t m_HelpText = -1;
    bool m_bIsIndented = false;
    bool m_bIsMarked = false; // the difficulty that is chosen
    bool m_bCanGoLeft = false;
    bool m_bCanGoRight = false;
    bool m_bIsUsable = true;               // else it is grey
    const OptionField* m_pField = nullptr; // null for one that the player cannot change here
    int32_t m_Value = -1;                  // of a bar how many steps, of a language the number of its picture, else a text; -1 for none
};

/** @brief One of the two arrows beside a value. */
enum class OptionArrow : uint32_t
{
    None,
    Left,
    Right,
};

/** @brief What the options' menu asks of its picture and of the game. Ours, so that a test can do without them. */
class OptionView
{
public:
    /** @brief A page as it stands; it is called again whenever something on it changes. */
    struct Page
    {
        bool m_bIsFirst = false; // the title's own list, before all others
        OptionPage m_Which = OptionPage::Settings;
        std::span<const OptionRow> m_Rows;
        int32_t m_FirstRow = 0; // at the top of the window
        int32_t m_Chosen = 0;
    };

    virtual ~OptionView(void) = default;

    /** @brief The rows of a list; none if it is not there. */
    virtual std::span<const OptionSettingItemListParam::Item> GetList(const char* FileName) const = 0;
    virtual void ShowPage(const Page& Shown) = 0;

    /** @brief The row under the pointer, whose place is 0 to 1 over the picture, counted from the top of the window; -1 for none. */
    virtual int32_t FindRowAt(float X, float Y) const = 0;

    /** @brief The arrow under the pointer, in any of the rows. */
    virtual OptionArrow FindArrowAt(float X, float Y) const = 0;

    /** @brief A window with a question or something to know, by its number. */
    virtual void OpenWindow(uint32_t Number) = 0;
    virtual bool IsWindowOpen(void) const = 0;
    virtual bool HasSaidYes(void) const = 0;

    virtual void PlaySe(OptionSound Sound) = 0;
    virtual void Close(void) = 0;
    virtual bool IsGone(void) const = 0;

    /** @brief The settings that count now. */
    virtual const SystemSaveData& GetSettings(void) const = 0;
    virtual void PreviewVolumes(const SystemSaveData& Settings) = 0;

    /** @brief These count from now on, and are saved; what comes of that the player is told in a window. */
    virtual void Store(const SystemSaveData& Settings) = 0;
};

/**
 * @brief The options' menu. Class name from RTTI (vtable 0x140BE4540), the logic of 0x140496820 (read). From the title it begins with a
 * list of its own; from the home with the pages of settings. All changes are made in a copy, and count when the player says so. Not built:
 * the player's own keys, brightness and size of the window, whose pages have pictures of their own, clothes, the greeting and the credits.
 */
class OptionMenuRootSequence
{
public:
    /** @brief What follows when it is over. */
    enum class Result : uint32_t
    {
        None,
        Load,  // the menu of the save files
        Title,
        Quit,  // the whole program
    };

    static constexpr int32_t kShownRows = 9; // at a time, in the picture

    OptionMenuRootSequence(OptionView& View, bool IsFromHome, const OptionProgress& Progress);

    void Start(void);
    void Update(const MenuInput& Input, float DeltaSeconds);

    bool IsDone(void) const noexcept { return m_State == State::Gone; }
    Result GetResult(void) const noexcept { return m_Result; }

    /** @brief Whether a button would count now. */
    bool IsListening(void) const noexcept { return m_State == State::Chooses && !m_View.IsWindowOpen(); }

    /** @brief The values and arrows as they are now; also to be called when the texts have changed. */
    void Refresh(void);

private:
    enum class State : uint32_t
    {
        Chooses,
        Closes,
        Gone,
    };

    /** @brief What the window that is open is about. */
    enum class Question : uint32_t
    {
        None,
        SaveChanges,
        Defaults,
        AllDefaults,
        OtherLanguage,        // with "apply"
        OtherLanguageAndBack, // with leaving the page
        AutoBattle,           // after the easiest difficulty was chosen
        Load,
        Title,
        Quit,
        GoBack, // nothing to answer: the page is left once it is closed
    };

    void ShowList(bool IsFirst, OptionPage Page, int32_t Chosen);
    void AddFriendlyFire(void);
    bool IsUsable(size_t Row) const noexcept;
    void Scroll(void) noexcept;

    void Decide(void);
    void DecideFirst(int32_t NameText);
    void DecideDifficulty(int32_t NameText);
    void DecideOthers(int32_t Row);
    void Change(bool IsLeft);
    void Cancel(void);
    void GoBack(void);
    void Answer(void);

    void Ask(uint32_t Window, Question About);
    void Store(void);
    void Reset(void);
    void Finish(Result Next);
    bool IsChanged(void) const noexcept;
    bool IsPageOfAll(OptionPage Page) const noexcept;

    OptionView& m_View;
    bool m_bIsFromHome;                          // +0x81C8
    OptionProgress m_Progress;
    std::unique_ptr<SystemSaveData> m_Copy;      // +0x40
    std::unique_ptr<SystemSaveData> m_NewPlayer; // for the defaults
    State m_State = State::Gone;
    Result m_Result = Result::None;
    Question m_Question = Question::None;
    bool m_bIsFirst = false;                     // +0x81CA
    OptionPage m_Page = OptionPage::Settings;    // +0x81C4
    bool m_bCameFromDifficulty = false;          // +0x81E9: the page of automatic fighting leads back to the first list then
    int32_t m_ChosenFirst = 0;                   // in the lists before this one
    int32_t m_ChosenPage = 0;
    std::vector<OptionRow> m_Rows;
    int32_t m_FirstRow = 0;
    ButtonSelectionController m_Selection;
};
