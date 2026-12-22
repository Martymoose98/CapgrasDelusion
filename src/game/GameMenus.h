#pragma once

#include <optional>

#include "game/TitleMenu.h"

class TitleScreen;

/**
 * @brief The menus that fill the screen between the maps, as the script above all others asks for them. Ours: it stands for UIManager
 * (0x14007DB30), which opens its menus by number (0x140086170), as far as they are built.
 */
class GameMenus
{
public:
    static GameMenus& GetInstance(void);

    /** @brief Whose title it is; it has to stay. */
    void SetTitle(TitleScreen& Title) noexcept { m_pTitle = &Title; }

    /** @brief Number 0. */
    void OpenTitle(TitleMenuRootSequence::StartMode Mode);

    /** @brief Its files are there. */
    bool IsTitleReady(void) const;

    /** @brief What the player has chosen; nothing as long as the title is there. */
    std::optional<TitleMenuRootSequence::Result> GetTitleChoice(void) const;
    void CloseTitle(void);

    /** @brief Nothing of it is left. */
    bool IsTitleClosed(void) const;

private:
    TitleScreen* m_pTitle = nullptr;
};
