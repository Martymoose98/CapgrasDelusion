#pragma once

#include <optional>
#include <string>

#include "game/GameOverMenu.h"
#include "game/MenuInput.h"
#include "game/OptionMenu.h"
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
    void CloseTitle(void);

    /** @brief Nothing of it is left. */
    bool IsTitleClosed(void) const;

    /** @brief Number 12. */
    void OpenNameInput(void);

    /** @brief The player has decided. */
    bool IsNameInputDone(void) const;

    /** @brief The name; nothing if the player wants to go back. If nobody can be asked it is the one that a new game has. */
    std::optional<std::string> GetName(void) const;
    void CloseNameInput(void);
    bool IsNameInputClosed(void) const;

    /** @brief Number 13. @param IsFromHome over a map, which stands still meanwhile */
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
     * the window is no longer the active one; that the button's way is the other one there is inferred.
     * @param IsWindowActive counts only after SetOpensWithoutFocus(true)
     */
    void UpdateHome(const MenuInput& Input, bool IsWindowActive);

    /** @brief Number 10, by a button of its own. In 0x14070D9B0 (read). */
    void UpdateLargeMap(const MenuInput& Input);

    /** @brief Number 9, by a script. Nothing if nobody can be asked. 0x1400D1870 (read). */
    void OpenShop(const ShopRegister::Shop& Shop);

    /** @brief Until nothing of it is left. */
    bool IsShopOpen(void) const;

    /** @brief Closes it when the player has left. */
    void UpdateShop(void);

    /** @brief Number 6: a letter or another paper, by the thing that it is. In 0x140509560 (read). */
    void OpenDocument(int32_t Item);

    /** @brief Whether the home menu, one of its lists, the book, the large map or a shop is there: menus under which the whole game stands still. */
    bool IsPlayersMenuOpen(void) const;

    /** @brief Whether a menu wants the gauges away: the book does while its lower half is seen. */
    bool HidesGauges(void) const;

    /** @brief Whether the home menu opens by itself when the player turns to another window. Ours: retail always does it. */
    void SetOpensWithoutFocus(bool Value) noexcept { m_bOpensWithoutFocus = Value; }

    /** @brief Number 7. @param SavePoint the mail box, for saving */
    void OpenSaveMenu(SaveloadMenuRootSequence::Mode Purpose, int32_t SavePoint);
    bool IsSaveMenuDone(void) const;

    /** @brief The file that was saved or loaded, or SaveloadMenuRootSequence::kNoSlot. */
    int32_t GetSaveSlot(void) const;
    void CloseSaveMenu(void);
    bool IsSaveMenuClosed(void) const;

private:
    /** @brief The options that the home has opened: what follows them. */
    void UpdateOptions(void);
    void UpdateLoad(void);

    /** @brief Closes the menus that are over by themselves: the book. */
    void UpdateBook(void);

    bool m_bLoadsOverMap = false; // the menu of the save files is open over a map
    bool m_bIsHomeAsked = false; // from its opening until the choice was looked at
    bool m_bOpensWithoutFocus = false;
    bool m_bWasWindowActive = false;
    bool m_bHasLostFocus = false; // until the menu has opened for it, or the player is back
};
