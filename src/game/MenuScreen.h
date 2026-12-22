#pragma once

#include "libtp/fwk/GameLoopTask.h"

/**
 * @brief A menu as a task of its own, which UIManager opens by its number. Ours: in retail the menus are MenuSequences in the tasks of the
 * UI (0x140082400 and 0x140082250).
 */
class MenuScreen : public tp::fwk::GameLoopTask
{
public:
    /** @brief Its files are there, or it has failed. */
    virtual bool IsReady(void) const noexcept = 0;

    /** @brief The player has decided, or it has failed. */
    virtual bool IsDone(void) const noexcept = 0;

    /** @brief Nothing of it is there: it was not shown yet, or it is over. */
    virtual bool IsClosed(void) const noexcept = 0;
};
