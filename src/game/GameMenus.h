#pragma once

#include <optional>
#include <string>

#include "game/GameOverMenu.h"
#include "game/MenuInput.h"
#include "game/OptionMenu.h"
#include "game/RecordScreen.h"
#include "game/SaveMenu.h"
#include "game/ShopRegister.h"
#include "game/TitleMenu.h"

/**
 * @brief The menus that fill the screen between the maps, as the script above all others asks for them: what goes into them and what comes
 * out. UIManager opens and closes them, by their number. Ours; in retail each menu has a context for it (TitleMenuContext for one).
 */
class GameMenus
{
public:
    static GameMenus& GetInstance(void);

    /** @brief Number 0. */
    void OpenTitle(TitleMenuRootSequence::StartMode Mode);

    /** @brief Its files are there. */
    bool IsTitleReady(void) const;

    /** @brief What the player has chosen; nothing as long as the title is there. */
    std::optional<TitleMenuRootSequence::Result> GetTitleChoice(void) const;

    /** @brief The one that was chosen for a new game, 0 to 2. */
    uint32_t GetTitleDifficulty(void) const;

    /** @brief The one that was chosen, and what is done before it. Only after Result::Chapter. Ours. */
    const ChapterMenu* GetTitleChapter(void) const;
    void CloseTitle(void);

    /** @brief Nothing of it is left. */
    bool IsTitleClosed(void) const;

    /** @brief Number 12. @param QuestionText for a script that judges the answer; 0 for the name of a new game */
    void OpenNameInput(int32_t QuestionText = 0);

    /** @brief The player has decided. */
    bool IsNameInputDone(void) const;

    /** @brief The name; nothing if the player wants to go back. If nobody can be asked it is the one that a new game has. */
    std::optional<std::string> GetName(void) const;
    void CloseNameInput(void);
    bool IsNameInputClosed(void) const;

    /** @brief Number 13. @param IsFromHome over a map, which stands still meanwhile */
    /**
     * @brief Where the player wants to go from a place of travelling: a menu for harbours, wells and the way to a save, and for lifts and
     * the like a list as in a talk. 0x1403B94C0 (read). The function SelectWarpPoint of the map's script gets the answer, 0x1403B9320
     * (read).
     * @return false when there is nowhere to go
     */
    bool OpenTravel(int32_t Here);
    bool IsTravelOpen(void) const;

    /** @brief The two maps with the client of the quest that the player was sent to. 0x1400CCF70 (read). */
    void OpenQuestMap(void);
    bool IsQuestMapOpen(void) const;

    void OpenOptions(bool IsFromHome);
    bool IsOptionsDone(void) const;

    /** @brief What the player wants next. */
    OptionMenuRootSequence::Result GetOptionsResult(void) const;
    void CloseOptions(void);

    /** @brief Number 14. */
    void OpenGameOver(void);
    bool IsGameOverDone(void) const;

    /** @brief What the player has chosen. If nobody can be asked the game goes on again. */
    GameOverRootSequence::Result GetGameOverResult(void) const;
    void CloseGameOver(void);

    /**
     * @brief Number 2, which the player's button opens over a map, and what they choose there. 0x140087328 (read), which also opens it when
     * the window is no longer the active one. It opens when the button is let go; who holds it for a second gets number 19, the magic on the
     * buttons (0x14070D7C0, read; the second is inferred: the length is in a file, and 60 frames are what it is without that).
     * @param IsWindowActive counts only after SetOpensWithoutFocus(true)
     */
    void UpdateHome(const MenuInput& Input, bool IsWindowActive, float DeltaSeconds);

    /** @brief Number 10, by a button of its own. In 0x14070D9B0 (read). */
    void UpdateLargeMap(const MenuInput& Input);

    /** @brief Number 9, by a script. Nothing if nobody can be asked. 0x1400D1870 (read). */
    void OpenShop(const ShopRegister::Shop& Shop);

    /** @brief Until nothing of it is left. */
    bool IsShopOpen(void) const;

    /** @brief Closes it when the player has left. */
    void UpdateShop(void);

    /** @brief Number 6: a letter or another paper. 0x1400CD170, 0x1400CD200 and 0x1400CD400 (read). */
    void OpenRecord(const RecordScreen::Request& What);

    /** @brief The same for the book, by the thing that it is. In 0x140509560 (read). */
    void OpenDocument(int32_t Item);

    /** @brief Until nothing of it is left. */
    bool IsRecordOpen(void) const;

    /** @brief Whether it still moves by itself. */
    bool IsRecordMoving(void) const;

    /** @brief Closes it when the player has read it. */
    void UpdateRecord(void);

    /** @param AtOnce without its last picture. 0x1400CC810 (read) */
    void CloseRecord(bool AtOnce);

    /** @brief Whether the home menu, one of its lists, the book, the large map or a shop is there: menus under which the whole game stands still. */
    bool IsPlayersMenuOpen(void) const;

    /** @brief Whether a menu wants the gauges away: a paper and a shop (0x140456210) do, and the book while its lower half is seen. */
    bool HidesGauges(void) const;

    /** @brief Whether the home menu opens by itself when the player turns to another window. Ours: retail always does it. */
    void SetOpensWithoutFocus(bool Value) noexcept { m_bOpensWithoutFocus = Value; }

    /** @brief Number 7. @param SavePoint the mail box, for saving */
    void OpenSaveMenu(SaveloadMenuRootSequence::Mode Purpose, int32_t SavePoint, bool IsAfterCredits = false);
    bool IsSaveMenuDone(void) const;

    /** @brief The file that was saved or loaded, or SaveloadMenuRootSequence::kNoSlot. */
    int32_t GetSaveSlot(void) const;
    void CloseSaveMenu(void);
    bool IsSaveMenuClosed(void) const;

private:
    /** @brief What the button of the home menu asks for in this frame. */
    enum class HomeWish
    {
        None,
        Home,
        Magic,
    };

    HomeWish FindHomeWish(const MenuInput& Input, float DeltaSeconds);

    /**
     * @brief The four lists that have buttons of their own: things, and three kinds of weapons. Once all three can be used, one of the two
     * ways to press such a button, short and long, takes the last weapon of its kind at once; the setting says which. 0x14070D4C0 (read).
     */
    void UpdateQuickLists(const MenuInput& Input, float DeltaSeconds);

    /** @brief The options that the home has opened: what follows them. */
    void UpdateOptions(void);
    void UpdateTravel(void);
    void UpdateLoad(void);

    /** @brief Closes the menus that are over by themselves: the book, the magic on the buttons and the pages about playing. */
    void UpdateBook(void);

    bool m_bLoadsOverMap = false; // the menu of the save files is open over a map
    int32_t m_TravelsFrom = 0; // 0x1443649F8
    bool m_bIsHomeAsked = false; // from its opening until the choice was looked at
    bool m_bOpensWithoutFocus = false;
    bool m_bWasWindowActive = false;
    std::optional<size_t> m_QuickHeld; // the button that went down
    float m_QuickHeldSeconds = 0.0f;
    bool m_bIsHomeHeld = false;   // the home's button went down while the player could open a menu
    float m_HomeHeldSeconds = 0.0f;
    bool m_bHasLostFocus = false; // until the menu has opened for it, or the player is back
};
