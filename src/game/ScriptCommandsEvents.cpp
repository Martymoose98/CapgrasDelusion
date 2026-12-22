#include "game/ScriptCommands.h"

#include "capgras/Log.h"
#include "game/ScriptCallbacks.h"

/**
 * @brief Commands about the scenes of the story. Of the scenes themselves nothing is built: what loads one, waits for it and plays its
 * music and its voices is missing here, and says so when a script calls it.
 */

/**
 * @brief A scene of the story: its number, and the function of the script that goes on when it is over; then two numbers of seconds and
 * whether it can be skipped (inferred from what 0x140428470 does with them). 0x140707DC0, 0x140707EA0 and 0x140707F80 (read).
 *
 * OURS, not the game's: the scene is over at once. In retail the script goes on while it plays, and ScriptEventItem asks for the function
 * at its end. Here the function comes when the script has done what else it wants to do, so the order is the same and only the scene is
 * missing.
 */
static void SkipEventScene(ScriptCall& Call)
{
    const char* const pFunction = Call.GetText(1);
    capgras::NotBuilt(0x140428470, "scenes of the story: each of them is over at once");

    if (*pFunction != '\0')
    {
        ScriptCallbacks::GetInstance().Request(pFunction);
    }
}

static constexpr ScriptCommand kEventCommands[] = {
    { "_StartEventScene", &SkipEventScene },
    { "_StartEventScene2", &SkipEventScene },
    { "_StartEventScene3", &SkipEventScene },
};

std::span<const ScriptCommand> GetEventCommands(void) noexcept
{
    return kEventCommands;
}
