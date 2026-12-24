#include "game/ScriptCommands.h"

#include <algorithm>
#include <iterator>

#include "capgras/Log.h"
#include "game/CAudioMan.h"
#include "game/CItemDatabase.h"
#include "game/CPlayerParam.h"
#include "game/CScriptMan.h"
#include "game/CTitleTask.h"
#include "game/GameProgress.h"
#include "game/ItemNotes.h"
#include "game/PlayableManager.h"
#include "game/QuestTable.h"
#include "game/WeaponMan.h"

/** @brief Commands about what goes into a save file: flags, counters, things, magic, the time played. */

using Set = GameProgress::Set;

// ---- flags and counters of the story ----------------------------------------------------------------------------------------------------

/** @brief 0x1406ED0F0 and 0x1406ED9C0 (read). */
template <Set Which>
static void IsFlag(ScriptCall& Call)
{
    Call.Answer(GameProgress::GetInstance().IsFlagOn(Which, Call.GetInt(0)) ? 1 : 0);
}

/** @brief 0x1406E9B40, 0x140706FD0 and their opposites (read). */
template <Set Which, bool IsOn>
static void SetFlag(ScriptCall& Call)
{
    GameProgress::GetInstance().SetFlag(Which, Call.GetInt(0), IsOn);
}

/** @brief From the first to the last, both included. 0x1406E9B70 (read) and those like it. */
template <Set Which, bool IsOn>
static void SetFlags(ScriptCall& Call)
{
    for (int32_t Flag = Call.GetInt(0); Flag <= Call.GetInt(1); ++Flag)
    {
        GameProgress::GetInstance().SetFlag(Which, Flag, IsOn);
    }
}

/** @brief From the first to the last: 1 if all of them are on, -1 if only some are, and 0 if none is. 0x1406ED150 (read). */
static void AreGameFlags(ScriptCall& Call)
{
    static constexpr int32_t kAll = 1;
    static constexpr int32_t kSome = -1;

    bool AreAllOn = true;
    bool IsOneOn = false;

    for (int32_t Flag = Call.GetInt(0); Flag <= Call.GetInt(1); ++Flag)
    {
        const bool IsOn = GameProgress::GetInstance().IsFlagOn(Set::Game, Flag);
        AreAllOn = AreAllOn && IsOn;
        IsOneOn = IsOneOn || IsOn;
    }

    Call.Answer(!IsOneOn ? 0 : AreAllOn ? kAll : kSome);
}

template <Set Which>
static void GetCounter(ScriptCall& Call)
{
    Call.Answer(GameProgress::GetInstance().GetCounter(Which, Call.GetInt(0)));
}

template <Set Which>
static void SetCounter(ScriptCall& Call)
{
    GameProgress::GetInstance().SetCounter(Which, Call.GetInt(0), Call.GetInt(1));
}

template <Set Which, int32_t Step>
static void ChangeCounter(ScriptCall& Call)
{
    GameProgress& Progress = GameProgress::GetInstance();
    Progress.SetCounter(Which, Call.GetInt(0), Progress.GetCounter(Which, Call.GetInt(0)) + Step);
}

// ---- the save itself --------------------------------------------------------------------------------------------------------------------

/** @brief 0x1406E4490 and 0x1406F34F0 (read): what a restart of the map goes back to. */
static void BackupProgress(ScriptCall&)
{
    GameProgress::GetInstance().Backup();
}

static void RestoreProgress(ScriptCall&)
{
    GameProgress::GetInstance().Restore();
}

static constexpr int32_t kSecondsPerMinute = 60;
static constexpr int32_t kSecondsPerHour = 60 * kSecondsPerMinute;

/** @brief All of the time played in seconds, or its hours, minutes and seconds. 0x1406EB6D0, 0x1406EB710 and the two behind it (read). */
template <int32_t UnitSeconds, int32_t LimitSeconds>
static void GetPlayTime(ScriptCall& Call)
{
    const auto Seconds = static_cast<int32_t>(GameProgress::GetInstance().GetData().m_PlaySeconds);

    Call.Answer((LimitSeconds != 0 ? Seconds % LimitSeconds : Seconds) / UnitSeconds);
}

/** @brief 0x1406E5C60 (read). */
static void ClearPlayTime(ScriptCall&)
{
    GameProgress::GetInstance().GetData().m_PlaySeconds = 0.0;
}

/** @brief 0x1406FE9D0 (read): what may be shown while a map loads. The numbers from 23 on belong to the new version. */
static void AllowLoadingMessage(ScriptCall& Call)
{
    static constexpr int32_t kFirstNew = 23;
    static constexpr int32_t kNewCount = 64;
    GameSaveData& Data = GameProgress::GetInstance().GetData();
    const int32_t Number = Call.GetInt(0);
    const bool IsAllowed = Call.GetInt(1) != 0;

    if (Number < 0 || Number >= kFirstNew + kNewCount)
    {
        return;
    }

    if (Number < kFirstNew)
    {
        const uint32_t Bit = 1u << Number;
        Data.m_LoadingMessages = IsAllowed ? Data.m_LoadingMessages | Bit : Data.m_LoadingMessages & ~Bit;
    }
    else
    {
        const uint64_t Bit = 1ull << (Number - kFirstNew);
        Data.m_SnowLoadingMessages = IsAllowed ? Data.m_SnowLoadingMessages | Bit : Data.m_SnowLoadingMessages & ~Bit;
    }
}

// ---- what the player has -------------------------------------------------------------------------------------------------------------

/** @brief Of a weapon there is one if the player has it at just the level that the number says. 0x1403B6240 (read). */
static int32_t CountThing(int32_t Item) noexcept
{
    const GameProgress& Progress = GameProgress::GetInstance();
    const int32_t Weapon = WeaponMan::GetWeaponOfItem(Item);

    if (Weapon < 0)
    {
        return Progress.GetItemCount(Item);
    }

    return Progress.GetData().m_WeaponLevels[Weapon] == WeaponMan::GetLevelOfItem(Item) ? 1 : 0;
}

/** @brief 0x1406EB1B0 (read). */
static void GetItemCount(ScriptCall& Call)
{
    Call.Answer(CountThing(Call.GetInt(0)));
}

/**
 * @brief 0x1406FC7B0 and 0x1406E4180 with 0x1403B68C0, 0x1403B4B60 and 0x1403B6DB0 (read). The table of all things says how many of one a
 * player can have: 99, 10 or 1. A weapon comes with the level that is in its number, or goes.
 */
static void ChangeItemCount(int32_t Item, int32_t Count)
{
    static constexpr int32_t kMost = 99; // without the table

    if (const int32_t Weapon = WeaponMan::GetWeaponOfItem(Item); Weapon >= 0)
    {
        GameProgress::GetInstance().SetWeaponLevel(Weapon, Count > 0 ? WeaponMan::GetLevelOfItem(Item) : GameSaveData::kNone);
        return;
    }

    const ItemRecord* const pItem = CItemDatabase::GetInstance().Find(Item);
    GameProgress::GetInstance().SetItemCount(Item, std::clamp(Count, 0, pItem != nullptr ? pItem->GetMostCount() : kMost));
}

static void SetItemCount(ScriptCall& Call)
{
    ChangeItemCount(Call.GetInt(0), Call.GetInt(1));
}

static void AddItems(ScriptCall& Call)
{
    const int32_t Before = CountThing(Call.GetInt(0));

    // A weapon of another level than the number says cannot be taken away with it.
    if (Before != 0 || Call.GetInt(1) > 0)
    {
        ChangeItemCount(Call.GetInt(0), Before + Call.GetInt(1));
    }
}

/** @brief 0x1406FC0A0 (read). */
static void GiveCastleKey(ScriptCall& Call)
{
    GameProgress::GetInstance().GiveCastleKey(Call.GetInt(0));
}

/** @brief 0x1406F2080 (read). */
static void TakeCastleKeys(ScriptCall&)
{
    GameProgress::GetInstance().TakeCastleKeys();
}

/** @brief 0x1406E42E0 (read): a level that this reaches comes at once, without the picture of it. Only if there is a player. */
static void AddExperience(ScriptCall& Call)
{
    if (snow::PlayableManager::GetInstance().GetPlayer() != nullptr)
    {
        CPlayerParam::Get(0).AddExperience(Call.GetInt(0));
    }
}

/** @brief 0x1406EB3D0 and 0x1406E4260 (read). */
static void GetMoney(ScriptCall& Call)
{
    Call.Answer(GameProgress::GetInstance().GetData().m_Money);
}

static void AddMoney(ScriptCall& Call)
{
    GameProgress::GetInstance().AddMoney(Call.GetInt(0));
}

/** @brief 0x1406EDCE0 (read). */
static void LearnMagic(ScriptCall& Call)
{
    if (Call.GetInt(0) > 0)
    {
        GameProgress::GetInstance().SetMagic(Call.GetInt(0), Call.GetInt(1) != 0);
    }
}

/** @brief 0x1406ED400 (read). */
static void IsLearnMagic(ScriptCall& Call)
{
    Call.Answer(Call.GetInt(0) > 0 && GameProgress::GetInstance().HasMagic(Call.GetInt(0)) ? 1 : 0);
}

/** @brief 0x1406FDF50 (read): whatever lies on a button is learned, too. */
static void SetMagicSlot(ScriptCall& Call)
{
    GameProgress& Progress = GameProgress::GetInstance();
    Progress.SetMagicSlot(Call.GetInt(0), Call.GetInt(1));
    Progress.SetMagic(Call.GetInt(1), true);
}

/** @brief 0x1406EB250 (read). */
static void GetMagicSlot(ScriptCall& Call)
{
    Call.Answer(GameProgress::GetInstance().GetMagicSlot(Call.GetInt(0)));
}

/** @brief 0x1406F8990, 0x1406FDF40, 0x1406E4480 and 0x1406F34E0 (read): one call each. */
template <void (GameProgress::*Function)(void) noexcept>
static void ChangeMagicSlots(ScriptCall&)
{
    (GameProgress::GetInstance().*Function)();
}

/** @brief 0x1406FC0D0 (read): the book that speaks. */
static void SetHaveWhiteBook(ScriptCall& Call)
{
    GameProgress::GetInstance().GetData().m_bHasWhiteBook = Call.GetInt(0) != 0 ? 1 : 0;
}

/** @brief Who the player is, by the scripts' own numbers. 0x1406FFC50 (read). It counts when the next map makes them. */
static void SetPlayerModel(ScriptCall& Call)
{
    static constexpr int32_t kModels[] = { 1, 0, 2, 3, 4 };
    const auto Number = static_cast<uint32_t>(Call.GetInt(0));

    if (Number < std::size(kModels))
    {
        GameProgress::GetInstance().GetData().m_PlayerModel = kModels[Number];
    }
}

/** @brief The mark on the map. 0x140700A60 and 0x1406EBD80 (read), which leave the height out. */
static void SetQuestPlace(ScriptCall& Call)
{
    GameSaveData& Data = GameProgress::GetInstance().GetData();
    Data.m_QuestPlace[0] = Call.GetFloat(0);
    Data.m_QuestPlace[1] = Call.GetFloat(2);
}

template <size_t Axis>
static void GetQuestPlace(ScriptCall& Call)
{
    Call.Answer(GameProgress::GetInstance().GetData().m_QuestPlace[Axis]);
}

// ---- the player's settings and the program -------------------------------------------------------------------------------------------

/** @brief Whether an ending was reached in any save. 0x1406ECF50 and 0x1406ECFA0 (read). */
template <EndingFlag Ending>
static void HasSeenEnding(ScriptCall& Call)
{
    Call.Answer((CScriptMan::GetInstance().GetSettings().m_Endings & Ending) != 0 ? 1 : 0);
}

/** @brief 0 for Japanese, 1 for English and so on. 0x1406EAFC0 (read). */
static void GetGameLanguage(ScriptCall& Call)
{
    Call.Answer(static_cast<int32_t>(CScriptMan::GetInstance().GetSettings().m_Language) - static_cast<int32_t>(TextLanguage::Japanese));
}

/** @brief One of 128 words that the player gets to know. 0x140706C10 with 0x1403C6B10 (read). */
static void LearnWord(ScriptCall& Call)
{
    static constexpr uint32_t kWordBits = 64;
    auto& Words = GameProgress::GetInstance().GetData().m_Words;
    const auto Word = static_cast<uint32_t>(Call.GetInt(0));

    if (Word < std::size(Words) * kWordBits)
    {
        Words[Word / kWordBits] |= 1ull << (Word % kWordBits);
    }
}

/** @brief The quest that somebody asked the player for. 0x1403BA0D0 (read). */
static void GetMediatedQuest(ScriptCall& Call)
{
    Call.Answer(GameProgress::GetInstance().GetData().m_MediatedQuest);
}

/** @brief 0x1406EB310 (read): how many there are that somebody would ask the player for. */
static void CountOfferedQuests(ScriptCall& Call) { Call.Answer(QuestTable::GetInstance().CountOffered()); }

/** @brief 0x1406EE1D0 (read). */
static void BeginQuest(ScriptCall& Call) { QuestTable::GetInstance().Begin(Call.GetInt(0)); }

/**
 * @brief Whether the player is in the chapters that came later. 0x1406ED770 and 0x1406FEC60 (read) share one flag, 0x1411FDFAC, which
 * nothing else asks for (measured) and no save file keeps.
 */
static bool s_bIsInLaterChapters = false;

static void IsInLaterChapters(ScriptCall& Call) { Call.Answer(s_bIsInLaterChapters ? 1 : 0); }
static void SetInLaterChapters(ScriptCall& Call) { s_bIsInLaterChapters = Call.GetInt(0) != 0; }

/** @brief The quest that goes on: 0x1406EA880 (read) asks 0x1400EA050, which only returns -1. The commands that would set it are empty. */
static void GetCurrentQuest(ScriptCall& Call) { Call.Answer(-1); }

/**
 * @brief What the PC version always says yes to: 0x1406ED050 and 0x1406ECE60 (read) ask 0x14003EA60, which is `return true`; 0x1406ED3E0
 * (read) answers 1 itself. By that one the first map knows that the story begins.
 */
static void AnswerYes(ScriptCall& Call)
{
    Call.Answer(1);
}

/**
 * @brief A thing, and whether the player has got it or the bag was full. 0x1406EE420 (read). The thing itself comes by another command. Not
 * built: the line in the log (0x1400C17B0).
 */
static void OpenItemAnnounce(ScriptCall& Call)
{
    static constexpr uint32_t kSound = 19;

    if (Call.GetInt(1) != 0)
    {
        ItemNotes::GetInstance().Show(Call.GetInt(0));
    }
    else
    {
        capgras::NotBuilt(0x140465010, "the note that the bag is full");
    }

    CAudioMan::GetInstance().PlaySe(kSound, nullptr);
}

static constexpr ScriptCommand kProgressCommands[] = {
    { "_GameCounterDec", &ChangeCounter<Set::Game, -1> },
    { "_GameCounterInc", &ChangeCounter<Set::Game, 1> },
    { "_GameFlagOff", &SetFlag<Set::Game, false> },
    { "_GameFlagOn", &SetFlag<Set::Game, true> },
    { "_GameFlagsOff", &SetFlags<Set::Game, false> },
    { "_GameFlagsOn", &SetFlags<Set::Game, true> },
    { "_GetGameCounter", &GetCounter<Set::Game> },
    { "_GetSnowGameCounter", &GetCounter<Set::Snow> },
    { "_IsGameFlag", &IsFlag<Set::Game> },
    { "_IsGameFlags", &AreGameFlags },
    { "_IsSnowGameFlag", &IsFlag<Set::Snow> },
    { "_SetGameCounter", &SetCounter<Set::Game> },
    { "_SetSnowGameCounter", &SetCounter<Set::Snow> },
    { "_SnowGameCounterDec", &ChangeCounter<Set::Snow, -1> },
    { "_SnowGameCounterInc", &ChangeCounter<Set::Snow, 1> },
    { "_SnowGameFlagOff", &SetFlag<Set::Snow, false> },
    { "_SnowGameFlagOn", &SetFlag<Set::Snow, true> },
    { "_SnowGameFlagsOff", &SetFlags<Set::Snow, false> },
    { "_SnowGameFlagsOn", &SetFlags<Set::Snow, true> },

    { "_GetGameRegion", &AnswerYes },
    { "_IsInTitleScript", &AnswerYes },
    { "_GetCurrentQuestId", &GetCurrentQuest },
    { "_GetMediateQuestId", &GetMediatedQuest },
    { "_GetMediateQuestNum", &CountOfferedQuests },
    { "_NoticeBeginQuest", &BeginQuest },
    { "_IsPlayDLC", &IsInLaterChapters },
    { "_SetPlayDLCFlag", &SetInLaterChapters },
    { "_SetWord", &LearnWord },
    { "_BackupSaveData", &BackupProgress },
    { "_ClearPlayTime", &ClearPlayTime },
    { "_GetPlayTime", &GetPlayTime<1, 0> },
    { "_GetPlayTimeHour", &GetPlayTime<kSecondsPerHour, 0> },
    { "_GetPlayTimeMin", &GetPlayTime<kSecondsPerMinute, kSecondsPerHour> },
    { "_GetPlayTimeSec", &GetPlayTime<1, kSecondsPerMinute> },
    { "_RestoreSaveData", &RestoreProgress },
    { "_SetOpenLoadingMessage", &AllowLoadingMessage },

    { "_AddItemNum", &AddItems },
    { "_OpenItemAnnounce", &OpenItemAnnounce },
    { "_AddMoney", &AddMoney },
    { "_AddPlayerExperienceNoEffect", &AddExperience },
    { "_SetHaveCastleKey", &GiveCastleKey },
    { "_ResetCastleKey", &TakeCastleKeys },
    { "_GetItemNum", &GetItemCount },
    { "_GetMoney", &GetMoney },
    { "_GetQSTDestinationX", &GetQuestPlace<0> },
    { "_GetQSTDestinationZ", &GetQuestPlace<1> },
    { "_LearnMagic", &LearnMagic },
    { "_SetMagicSlot", &SetMagicSlot },
    { "_GetMagicSlot", &GetMagicSlot },
    { "_IsLearnMagic", &IsLearnMagic },
    { "_SetDefaultMagicSetting", &ChangeMagicSlots<&GameProgress::SetDefaultMagicSlots> },
    { "_SetMagicSettingNothing", &ChangeMagicSlots<&GameProgress::ClearMagicSlots> },
    { "_BackupMagicSetting", &ChangeMagicSlots<&GameProgress::KeepMagicSlots> },
    { "_RestoreMagicSetting", &ChangeMagicSlots<&GameProgress::RestoreMagicSlots> },
    { "_SetHaveWhiteBook", &SetHaveWhiteBook },
    { "_SetItemNum", &SetItemCount },
    { "_SetPlayerModel", &SetPlayerModel },
    { "_SetQSTDestination", &SetQuestPlace },

    { "_GetGameLanguage", &GetGameLanguage },
    { "_IsChunkInstalled", &AnswerYes },
    { "_IsClearDScenario", &HasSeenEnding<kEndingD> },
    { "_IsClearEScenario", &HasSeenEnding<kEndingE> },
    { "_IsExistDLC", &AnswerYes },
};

std::span<const ScriptCommand> GetProgressCommands(void) noexcept
{
    return kProgressCommands;
}
