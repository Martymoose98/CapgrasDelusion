#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "game/ButtonSelectionController.h"
#include "game/GameSaveDataManager.h"
#include "game/InputBindings.h"
#include "game/MenuInput.h"
#include "game/OptionList.h"
#include "game/OptionOverlay.h"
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
    bool m_bIsNoticed = false;             // a key that is there twice
    const OptionField* m_pField = nullptr; // null for one that the player cannot change here
    int32_t m_Value = -1;                  // of a bar how many steps, of a language the number of its picture, else a text; -1 for none
    OptionWindowSize m_Size;               // of the window, instead of a value
    std::optional<uint32_t> m_Sign;        // the picture of a key or button, by ButtonSigns' numbers, instead of a value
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
        bool m_bIsKeys = false;  // the list of the keys, behind the page of the controls
        OptionPage m_Which = OptionPage::Settings;
        std::span<const OptionRow> m_Rows;
        int32_t m_FirstRow = 0; // at the top of the window
        int32_t m_Chosen = 0;
    };

    /** @brief A row on the page with the pad; -1 for none. */
    struct PadPlace
    {
        int32_t m_Column = -1;
        int32_t m_Row = -1;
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

    /** @brief The same for one that names an action, its button and the one that it would get. The numbers are those of the settings. */
    virtual void OpenButtonWindow(uint32_t Number, int32_t ActionText, uint8_t Button, uint8_t NewButton) = 0;

    /** @brief The small list over the page; without rows it goes. @param FirstRow at the top of its window */
    virtual void ShowDialog(std::span<const OptionDialogRow> Rows, int32_t FirstRow, int32_t Chosen) = 0;
    virtual int32_t FindDialogRowAt(float X, float Y) const = 0;

    /** @brief The page for the brightness, and what it does to the picture; without a value the page goes. */
    virtual void ShowBrightness(std::optional<int32_t> Value) = 0;
    virtual void PreviewBrightness(int32_t Value) = 0;

    /** @brief The page with the pad; it goes with null. */
    virtual void ShowPad(const OptionPadPage* pPage) = 0;
    virtual PadPlace FindPadPlaceAt(float X, float Y) const = 0;

    /** @brief The window that waits for a key and shows the one that is there now; it goes without one. */
    virtual void ShowKeyQuestion(std::optional<uint8_t> Key) = 0;

    /** @brief A key that went down in this frame, by the numbers of the settings. */
    virtual std::optional<uint8_t> FindPressedKey(void) const = 0;

    virtual std::vector<OptionWindowSize> GetWindowSizes(void) const = 0;

    /** @brief The buttons of a way to hold the pad, 0 to 6, by what they are for. */
    virtual std::array<uint8_t, InputBindings::kActions> GetPadLayout(int32_t Layout) const = 0;

    /** @brief Puts the usual buttons and keys into settings that have none yet. */
    virtual void FillButtons(SystemSaveData& Settings) const = 0;

    virtual void PlaySe(OptionSound Sound) = 0;
    virtual void Close(void) = 0;
    virtual bool IsGone(void) const = 0;

    /** @brief The pages of the licences, over everything; IsWindowOpen until the player has closed them. */
    virtual void ShowLicences(void) = 0;

    /** @brief The last words of the one who was given up for, once somebody has them. */
    virtual void PlayGreeting(void) = 0;

    /** @brief The credits of an ending, 0 for A and so on; -1 for those of the older game. @return false when nothing can show them */
    virtual bool ShowCredits(int32_t Ending) = 0;

    /** @brief The settings that count now. */
    virtual const SystemSaveData& GetSettings(void) const = 0;
    virtual void PreviewVolumes(const SystemSaveData& Settings) = 0;

    /** @brief These count from now on, and are saved; what comes of that the player is told in a window. */
    virtual void Store(const SystemSaveData& Settings) = 0;
};

/**
 * @brief The options' menu. Class name from RTTI (vtable 0x140BE4540), the logic of 0x140496820 (read). From the title it begins with a
 * list of its own; from the home with the pages of settings. All changes are made in a copy, and count when the player says so.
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
        Keys,        // with "apply"
        KeysAndBack, // with leaving their list
        GoBack,      // nothing to answer: the page is left once it is closed
    };

    void ShowList(bool IsFirst, OptionPage Page, int32_t Chosen);
    void AddFriendlyFire(void);
    bool IsUsable(size_t Row) const noexcept;
    void Scroll(void) noexcept;

    void Decide(void);
    void DecideFirst(int32_t NameText);
    void DecideDifficulty(int32_t NameText);
    void DecideOthers(int32_t Row);
    void DecideControls(int32_t Row);
    void DecideCredits(int32_t Row);
    void UpdateOverlay(const MenuInput& Input, float DeltaSeconds);
    void StoreKeys(bool Leaves);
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
    bool m_bIsKeyList = false;                   // +0x81D0 is 2: the list behind the last row of the controls
    std::unique_ptr<OptionOverlay> m_Overlay;    // +0x81CB, +0x81CC and +0x81D0
    bool m_bWaitsForRelease = false;             // ours: of the key that closed the last one
    bool m_bCameFromDifficulty = false;          // +0x81E9: the page of automatic fighting leads back to the first list then
    int32_t m_ChosenFirst = 0;                   // in the lists before this one
    int32_t m_ChosenPage = 0;
    std::vector<OptionRow> m_Rows;
    int32_t m_FirstRow = 0;
    ButtonSelectionController m_Selection;
};
