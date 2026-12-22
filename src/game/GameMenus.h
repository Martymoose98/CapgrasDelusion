#pragma once

#include <optional>
#include <string>

#include "game/GameOverMenu.h"
#include "game/SaveMenu.h"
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

    /** @brief Number 14. */
    void OpenGameOver(void);
    bool IsGameOverDone(void) const;

    /** @brief What the player has chosen. If nobody can be asked the game goes on again. */
    GameOverRootSequence::Result GetGameOverResult(void) const;
    void CloseGameOver(void);

    /** @brief Number 7. @param SavePoint the mail box, for saving */
    void OpenSaveMenu(SaveloadMenuRootSequence::Mode Purpose, int32_t SavePoint);
    bool IsSaveMenuDone(void) const;

    /** @brief The file that was saved or loaded, or SaveloadMenuRootSequence::kNoSlot. */
    int32_t GetSaveSlot(void) const;
    void CloseSaveMenu(void);
    bool IsSaveMenuClosed(void) const;
};
