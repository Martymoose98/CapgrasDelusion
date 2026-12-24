#include "game/CTalkWindow.h"
#include "game/GameMenus.h"
#include "game/GameProgress.h"
#include "game/MapInfoWindow.h"
#include "game/QuestTable.h"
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

// ---- Whom the player is sent to ---------------------------------------------------------------------------------------------------

/** @brief One sentence by the one who is asked for work. */
static void Say(int32_t Text)
{
    CTalkWindow& Window = CTalkWindow::GetInstance();
    Window.SetChoiceTitle(Text);
    Window.StartChoices();
}

/**
 * @brief The talk about who has something to do: up to three quests, what each is about, whether the player wants it, and where the client
 * is. 0x14070A140 (read). The steps are those of retail's source; what was chosen is kept as in retail, in the call.
 */
static bool StartQuestMediation(ScriptCall& Call)
{
    enum Step : int32_t
    {
        Step_Greeting = 13701,
        Step_Choosing = 13744,
        Step_About = 13768,
        Step_Asking = 13783,
        Step_Taken = 13796,
        Step_Map = 13806,
        Step_Bye = 13824,
    };

    enum Line : int32_t
    {
        Line_First = 1830000,
        Line_WhichOne = 1830100,
        Line_NoWork = 1830200,
        Line_Bye = 1830300,
        Line_Taken = 1830400,
        Line_Again = 1830600, // the player was sent to somebody before
        Line_NoneOfThem = 1200100,
    };

    static constexpr int32_t kNone = -1;
    static constexpr int32_t kMostQuests = 3;
    static constexpr int32_t kTakeIt = 2594; // the window that asks

    CTalkWindow& Window = CTalkWindow::GetInstance();
    MapInfoWindow& Question = MapInfoWindow::GetInstance();
    GameMenus& Menus = GameMenus::GetInstance();
    const QuestTable& Quests = QuestTable::GetInstance();
    int32_t& Sent = GameProgress::GetInstance().GetData().m_MediatedQuest;
    int32_t& Step = Call.m_State.m_Step;

    static int32_t s_Chosen = kNone; // 0x1450B9AE8

    const bool IsBusy = Window.IsOpen() || Question.IsOpen() || Menus.IsQuestMapOpen();

    if (Step != ScriptState::kStart && IsBusy)
    {
        return true;
    }

    switch (Step)
    {
    case ScriptState::kStart:
        Say(Sent >= 0 ? Line_Again : Line_First);
        Step = Step_Greeting;
        return true;

    case Step_Greeting:
    {
        int32_t Count = 0;
        Window.SetChoiceTitle(Line_WhichOne);

        for (int32_t Number = 0; Number < Quests.GetEnd() && Count < kMostQuests; ++Number)
        {
            if (Quests.IsOffered(Number))
            {
                Window.AddChoice(Quests.Find(Number)->m_TitleText, Number);
                ++Count;
            }
        }

        s_Chosen = kNone;

        if (Count == 0)
        {
            Say(Line_NoWork);
            Step = Step_Bye;
            return true;
        }

        Window.AddChoice(Line_NoneOfThem, kNone);
        Window.StartChoices([](int32_t Number) { s_Chosen = Number; });
        Step = Step_Choosing;
        return true;
    }

    case Step_Choosing:
        Call.m_Kept[1].Set(s_Chosen);

        if (const QuestRecord* const pQuest = Quests.Find(s_Chosen))
        {
            Say(pQuest->m_ClientText);
            Step = Step_About;
            return true;
        }

        break;

    case Step_About:
        if (const QuestRecord* const pQuest = Quests.Find(Call.m_Kept[1].GetInt()))
        {
            const int32_t Title[] = { pQuest->m_TitleText };
            Question.Open(kTakeIt, Title);
        }

        Step = Step_Asking;
        return true;

    case Step_Asking:
        if (Question.GetLastChoice() == 0)
        {
            Sent = Call.m_Kept[1].GetInt();
            Say(Line_Taken);
            Step = Step_Taken;
            return true;
        }

        break;

    case Step_Taken:
        Menus.OpenQuestMap();
        Step = Step_Map;
        return Menus.IsQuestMapOpen();

    default:
        return false;
    }

    Say(Line_Bye);
    Step = Step_Bye;

    return true;
}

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
    { "_StartQuestMediation", &StartQuestMediation },
};

std::span<const ScriptCommand> GetMenuCommands(void) noexcept
{
    return kCommands;
}
