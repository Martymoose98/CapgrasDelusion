#include "game/GameMenus.h"
#include "game/ScriptCommands.h"
#include "game/UIManager.h"

/**
 * @file
 * @brief The commands with which scripts take the menus away from the player and give them back, and open some of them.
 */

static void SetAllowed(int32_t Which, bool Value) noexcept
{
    if (Which >= 0 && Which < static_cast<int32_t>(UIManager::Switch::Count))
    {
        UIManager::GetInstance().SetAllowed(static_cast<UIManager::Switch>(Which), Value);
    }
}

/** @brief One of the seven switches. 0x1407070C0 and 0x140707100 (read). */
static void AllowMenu(ScriptCall& Call) { SetAllowed(Call.GetInt(0), true); }
static void ForbidMenu(ScriptCall& Call) { SetAllowed(Call.GetInt(0), false); }

/** @brief The first of them, which goes for all. 0x14070B960 and 0x14070B980 (read). */
static void AllowAllMenus(ScriptCall& /*Call*/) { UIManager::GetInstance().SetAllowed(UIManager::Switch::All, true); }
static void ForbidAllMenus(ScriptCall& /*Call*/) { UIManager::GetInstance().SetAllowed(UIManager::Switch::All, false); }

// ---- Letters and other papers ----------------------------------------------------------------------------------------------------

static constexpr int32_t kPageSound = 9; // what the book has when it turns a page, too
static constexpr int32_t kPaperAwaySound = 10;

/** @brief Opens in the first step of a command that waits, and then waits until it is closed again. */
static bool AwaitRecord(ScriptCall& Call, const RecordScreen::Request& What)
{
    static constexpr int32_t kEndAwaited = 1;

    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        Call.m_State.m_Step = kEndAwaited;
        GameMenus::GetInstance().OpenRecord(What);
    }

    return GameMenus::GetInstance().IsRecordOpen();
}

/** @brief (the thing that the paper is). 0x140709020 (read), and without waiting 0x1406EE540 and 0x1406EE5F0 (read). */
static RecordScreen::Request GetMemoPad(ScriptCall& Call)
{
    return { .m_Item = Call.GetInt(0), .m_OpenSound = kPageSound, .m_CloseSound = kPaperAwaySound };
}

static bool StartMemoPad(ScriptCall& Call) { return AwaitRecord(Call, GetMemoPad(Call)); }
static void OpenMemoPad(ScriptCall& Call) { GameMenus::GetInstance().OpenRecord(GetMemoPad(Call)); }

/**
 * @brief (file, picture, has a background, waits for the player, sound at the start, sound at the end): the file is that of 2010, and
 * nobody asks for it any more. 0x140707260 (read), where the sounds are always those of a page.
 */
static bool Start2DImage(ScriptCall& Call)
{
    return AwaitRecord(Call, { .m_Picture = Call.GetText(1),
                               .m_bHasBackground = Call.GetInt(2) != 0,
                               .m_OpenSound = kPageSound,
                               .m_CloseSound = kPaperAwaySound });
}

/** @brief The same without waiting, for a script that closes it again: (file, picture, background, sound, sound). 0x1406EE260 (read). */
static void Open2DImage(ScriptCall& Call)
{
    GameMenus::GetInstance().OpenRecord({ .m_Picture = Call.GetText(1),
                                          .m_bHasBackground = Call.GetInt(2) != 0,
                                          .m_bWaitsForPlayer = false,
                                          .m_OpenSound = Call.GetInt(3),
                                          .m_CloseSound = Call.GetInt(4) });
}

/** @brief (at once). 0x1406E5C80 (read), and without a number 0x1406E5DC0 (read). */
static void Close2DImage(ScriptCall& Call) { GameMenus::GetInstance().CloseRecord(Call.GetInt(0) != 0); }
static void CloseMemoPad(ScriptCall& /*Call*/) { GameMenus::GetInstance().CloseRecord(false); }

/** @brief 0x14070C2D0 (read). */
static bool WaitMemoPadAnimation(ScriptCall& /*Call*/) { return GameMenus::GetInstance().IsRecordMoving(); }

static constexpr ScriptCommand kCommands[] = {
    { "_SnowMenuActive", &AllowMenu },
    { "_SnowMenuDisactive", &ForbidMenu },
    { "_SystemMenuActive", &AllowAllMenus },
    { "_SystemMenuDisactive", &ForbidAllMenus },
    { "_StartMemoPad", &StartMemoPad },
    { "_OpenMemoPad", &OpenMemoPad },
    { "_OpenSpecialMemoPadForScriptWork", &OpenMemoPad },
    { "_CloseMemoPad", &CloseMemoPad },
    { "_Start2DImage", &Start2DImage },
    { "_Open2DImage", &Open2DImage },
    { "_Close2DImage", &Close2DImage },
    { "_WaitMemoPadAnimation", &WaitMemoPadAnimation },
};

std::span<const ScriptCommand> GetMenuCommands(void) noexcept
{
    return kCommands;
}
