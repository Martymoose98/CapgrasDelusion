#include "game/Chapters.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <iterator>
#include <string>

#include "game/GameProgress.h"

using Set = GameProgress::Set;

// ---- The tables ---------------------------------------------------------------------------------------------------------------------------

/** @brief Numbers of the places on the map of the world, as the scripts have them (QST_Destination_Setting, read). */
enum StepPlace : int32_t
{
    StepPlace_Village = 0,
    StepPlace_Cliff = 1,
    StepPlace_Desert = 3,
    StepPlace_Forest = 5,
    StepPlace_Mountain = 6,
    StepPlace_Harbour = 8,
    StepPlace_Mansion = 10,
    StepPlace_Stones = 12,
};

/** @brief Where that is on the map. In QST_Destination_Setting of every map (read). */
struct StepPoint
{
    StepPlace m_Place;
    float m_X;
    float m_Z;
};

static constexpr StepPoint kStepPoints[] = {
    { StepPlace_Village, 310.0f, 190.0f },  { StepPlace_Cliff, 100.0f, 160.0f },   { StepPlace_Desert, 580.0f, 260.0f },
    { StepPlace_Forest, 210.0f, 80.0f },    { StepPlace_Mountain, 320.0f, 60.0f }, { StepPlace_Harbour, 240.0f, 400.0f },
    { StepPlace_Mansion, 330.0f, 300.0f },  { StepPlace_Stones, 410.0f, 100.0f },
};

/** @brief Names of places on the map of the world. */
enum PlaceText : int32_t
{
    PlaceText_None = 0, // the last one, whose name would tell too much
    PlaceText_Library = 6420100,
    PlaceText_Village = 30030900,
    PlaceText_StoneTemple = 30031100,
    PlaceText_Cliff = 30031200,
    PlaceText_Harbour = 30031300,
    PlaceText_Mountain = 30031400,
    PlaceText_DesertTown = 30031500,
    PlaceText_Forest = 30031700,
    PlaceText_Mansion = 30031800,
};

/**
 * @brief The game has a title for most parts of its story, in nier_text.txd in front of those of its quests, and shows them nowhere that we
 * know of. Which chapter one belongs to: by the texts of what the player is to do there (inferred). The names are ours.
 */
enum StoryTitle : int32_t
{
    StoryTitle_None = 0, // the game has none, or it would tell too much
    StoryTitle_Beginning = 7000000,
    StoryTitle_StoneTemple = 7000100,
    StoryTitle_Cliff = 7000300,
    StoryTitle_CliffAgain = 7000400,
    StoryTitle_Mansion = 7000500,
    StoryTitle_Mountain = 7000600,
    StoryTitle_Harbour = 7000900,
    StoryTitle_Desert = 7001000,
    StoryTitle_EndOfFirstHalf = 7001200,
    StoryTitle_SecondHalf = 7001300,
    StoryTitle_MansionLater = 7001400,
    StoryTitle_DesertLater = 7001800,
    StoryTitle_CliffLater = 7001900,
    StoryTitle_Last = 7002000,
};

static constexpr int32_t kLastOfFirstHalf = 556;
static constexpr int32_t kBeforeTasks = 712;
static constexpr int32_t kAfterTasks = 857;

/** @brief The maps, the points and the texts of the next steps are those with which the scripts themselves go on from there (read). */
static constexpr Chapter kChapters[] = {
    { StoryTitle_Beginning, PlaceText_Village, "A_CENTER_VILLAGE_01", 8, 153, 0, StepPlace_Village, 0, StoryTask_None, false },
    { StoryTitle_StoneTemple, PlaceText_StoneTemple, "A_STONE_FIELD_01", 1, 189, 7232000, StepPlace_Stones, 0, StoryTask_None, false },
    { StoryTitle_Cliff, PlaceText_Cliff, "A_CLIFF_VILLAGE_01", 1, 239, 7244000, StepPlace_Cliff, 0, StoryTask_None, false },
    { StoryTitle_Mountain, PlaceText_Mountain, "A_MOUNT_FIELD_01", 1, 280, 7262000, StepPlace_Mountain, 0, StoryTask_None, false },
    { StoryTitle_Harbour, PlaceText_Harbour, "A_SOUTH_FIELD_01", 1, 325, 7264000, StepPlace_Harbour, 0, StoryTask_None, false },
    { StoryTitle_CliffAgain, PlaceText_Cliff, "A_CLIFF_VILLAGE_01", 1, 374, 7270000, StepPlace_Cliff, 0, StoryTask_None, false },
    { StoryTitle_Desert, PlaceText_DesertTown, "A_DESERT_FIELD_01", 1, 405, 0, StepPlace_Desert, 0, StoryTask_None, false },
    { StoryTitle_None, PlaceText_Forest, "C_FOREST_FIELD_01", 1, 473, 7342000, StepPlace_Forest, 0, StoryTask_None, false },
    { StoryTitle_Mansion, PlaceText_Mansion, "A_SOUTH_FIELD_01", 1, 501, 7278000, StepPlace_Mansion, 0, StoryTask_None, false },
    { StoryTitle_EndOfFirstHalf, PlaceText_Village, "A_CENTER_VILLAGE_01", 3, 526, 7280000, StepPlace_Village, 0, StoryTask_None, false },

    { StoryTitle_SecondHalf, PlaceText_Village, "B_CENTER_VILLAGE_01", 1, kLastOfFirstHalf, 0, StepPlace_Village, 0, StoryTask_None, true },
    { StoryTitle_MansionLater, PlaceText_Mansion, "B_SOUTH_FIELD_01", 1, 646, 7514000, StepPlace_Mansion, 0, StoryTask_None, true },
    { StoryTitle_None, PlaceText_Library, "B_CENTER_VILLAGE_01", 3, 677, 7522000, StepPlace_Village, 0, StoryTask_None, true },
    { StoryTitle_None, PlaceText_StoneTemple, "B_NORTH_FIELD_01", 1, 697, 7528000, StepPlace_Stones, 0, StoryTask_None, true },
    { StoryTitle_None, PlaceText_Mountain, "B_MOUNT_FIELD_01", 1, kBeforeTasks, 7538000, StepPlace_Mountain, 0, StoryTask_Mountain, true },
    { StoryTitle_None, PlaceText_Forest, "D_FOREST_FIELD_01", 1, kBeforeTasks, 7532000, StepPlace_Forest, 0, StoryTask_Forest, true },
    { StoryTitle_CliffLater, PlaceText_Cliff, "B_CLIFF_VILLAGE_01", 1, kBeforeTasks, 7572000, StepPlace_Cliff, 0, StoryTask_Cliff, true },
    { StoryTitle_None, PlaceText_Harbour, "B_SEASIDE_TOWN_01", 1, kBeforeTasks, 7614000, StepPlace_Harbour, 0, StoryTask_Harbour, true },
    { StoryTitle_DesertLater, PlaceText_DesertTown, "B_DESERT_FIELD_01", 1, kBeforeTasks, 7562000,
      StepPlace_Desert, 0, StoryTask_Desert, true },
    { StoryTitle_None, PlaceText_DesertTown, "B_DESERT_TOWN_01", 1, kBeforeTasks, 7568000,
      StepPlace_Desert, 0, StoryTask_DesertAgain, true },
    { StoryTitle_None, PlaceText_Mountain, "B_MOUNT_FIELD_01", 1, kBeforeTasks, 7534000,
      StepPlace_Mountain, 0, StoryTask_MountainAgain, true },
    { StoryTitle_Last, PlaceText_None, "B_CASTLE_FIELD_01", 1, kAfterTasks, 7584000,
      StepPlace_Stones, StoryTask_All, StoryTask_None, true },
};

/** @brief Something that the story gives, or takes. */
struct Gain
{
    enum class Kind : uint8_t
    {
        Flags,     // from the first number to the last
        FlagsOff,  //
        SnowFlags, //
        Thing,     // a number and how many
        Weapon,
        Magic,     // a number and the button it goes to, or none
        Experience,
        Money,
        WhiteBook,
        CastleKey,
    };

    static constexpr int32_t kNoSlot = -1;

    Kind m_Kind;
    int32_t m_First;
    int32_t m_Last = m_First;
};

/** @brief What comes with a flag of the story. */
struct StoryGain
{
    int32_t m_After;
    Gain m_Gain;
};

using enum Gain::Kind;

/**
 * @brief In the order of the flags, each with what the function that puts the flag on does besides, or one that comes before the next flag
 * (read). What is off again soon after is left out, and so are the flags of the quests that nobody has to do.
 */
static constexpr StoryGain kStoryGains[] = {
    { 153, { Flags, 0 } },
    { 153, { Flags, 71 } },
    { 153, { Weapon, 0 } },
    { 153, { Thing, 0, 5 } }, // to heal: what the developers' own beginning of a trial gives (A_TRIAL_01, read)
    { 153, { Thing, 1, 3 } },
    { 166, { Flags, 1300 } },
    { 166, { Flags, 73 } },
    { 166, { Flags, 112 } },
    { 166, { Thing, 723, 1 } },
    { 166, { Money, 2600 } },
    { 172, { Flags, 1301 } },
    { 175, { Flags, 1302 } },
    { 176, { Flags, 1303 } },
    { 176, { Thing, 304, 1 } },
    { 189, { Flags, 116 } },
    { 198, { Flags, 75 } },
    { 198, { Flags, 77 } },
    { 198, { Flags, 127 } },
    { 198, { Flags, 130 } },
    { 198, { WhiteBook, 1 } },
    { 198, { Magic, 3, 1 } },
    { 198, { Magic, 6, 0 } },
    { 201, { Experience, 700 } },
    { 217, { Flags, 1304 } },
    { 220, { Flags, 1305 } },
    { 222, { Flags, 137 } },
    { 240, { Flags, 79 } },
    { 248, { Flags, 129 } },
    { 248, { Magic, 5, Gain::kNoSlot } },
    { 248, { Experience, 4000 } },
    { 268, { FlagsOff, 251, 252 } },
    { 283, { Flags, 98 } },
    { 285, { Flags, 100 } },
    { 285, { Thing, 715, 1 } },
    { 285, { Thing, 716, 1 } },
    { 291, { SnowFlags, 1051 } },
    { 301, { Flags, 1314 } },
    { 308, { Flags, 102 } },
    { 308, { Flags, 132 } },
    { 308, { Magic, 8, Gain::kNoSlot } },
    { 308, { Experience, 6000 } },
    { 328, { Flags, 114 } },
    { 328, { Weapon, 9 } },
    { 331, { Flags, 81 } },
    { 337, { Flags, 1315 } },
    { 338, { Flags, 1316 } },
    { 339, { Flags, 1317 } },
    { 340, { Thing, 515, 1 } },
    { 340, { Thing, 531, 1 } },
    { 342, { Flags, 1329, 1330 } },
    { 346, { Money, 3000 } },
    { 374, { Flags, 1306 } },
    { 378, { Flags, 1308 } },
    { 386, { Flags, 1310 } },
    { 387, { Flags, 125 } },
    { 387, { Flags, 128 } },
    { 387, { Magic, 4, Gain::kNoSlot } },
    { 387, { Experience, 10000 } },
    { 405, { Flags, 1323 } },
    { 406, { Flags, 85 } },
    { 406, { Flags, 87 } },
    { 421, { FlagsOff, 420 } },
    { 431, { Flags, 1324 } },
    { 433, { Flags, 1325 } },
    { 433, { Thing, 265, 1 } },
    { 443, { Flags, 89 } },
    { 443, { Flags, 91 } },
    { 443, { Experience, 12000 } },
    { 444, { Flags, 1326 } },
    { 444, { Weapon, 6 } },
    { 445, { Flags, 133 } },
    { 445, { Magic, 9, Gain::kNoSlot } },
    { 445, { Experience, 9000 } },
    { 473, { Thing, 518, 1 } },
    { 475, { Flags, 93 } },
    { 475, { Flags, 134 } },
    { 475, { Magic, 10, Gain::kNoSlot } },
    { 481, { FlagsOff, 480 } },
    { 484, { Weapon, 12 } },
    { 501, { Flags, 1311 } },
    { 503, { Flags, 104 } },
    { 507, { Thing, 717, 1 } },
    { 512, { Flags, 106 } },
    { 512, { Flags, 131 } },
    { 512, { Magic, 7, Gain::kNoSlot } },
    { 512, { Experience, 13000 } },
    { 537, { Flags, 1328 } },
    { 539, { Thing, 267, 1 } },
    { 540, { FlagsOff, 1298, 1330 } },
    { 549, { Experience, 15000 } },
    { kLastOfFirstHalf, { FlagsOff, 125 } },
    { kLastOfFirstHalf, { Flags, 72 } },
    { kLastOfFirstHalf, { Experience, 40000 } },
    { 628, { Flags, 1368, 1376 } },
    { 629, { Flags, 1331 } },
    { 629, { Weapon, 20 } },
    { 629, { Weapon, 40 } },
    { 631, { Flags, 74 } },
    { 631, { Flags, 1332 } },
    { 647, { Flags, 115 } },
    { 648, { Flags, 105 } },
    { 648, { Thing, 525, 1 } },
    { 650, { Flags, 109 } },
    { 650, { Thing, 526, 1 } },
    { 651, { Thing, 527, 1 } },
    { 652, { Thing, 528, 1 } },
    { 652, { Thing, 322, 1 } },
    { 652, { Thing, 323, 1 } },
    { 653, { Flags, 111 } },
    { 654, { Flags, 126 } },
    { 654, { Experience, 15000 } },
    { 681, { Flags, 125 } },
    { 681, { Flags, 1334 } },
    { 681, { Flags, 1804 } },
    { 681, { Flags, 2002 } },
    { 681, { Experience, 21000 } },
    { 684, { SnowFlags, 40 } },
    { 698, { Flags, 113 } },
    { 701, { Flags, 78 } },
    { 702, { Flags, 76 } },
    { 711, { CastleKey, 0 } },
    { 711, { Experience, 30000 } },
};

/** @brief What comes with a task of the second half. */
struct TaskGain
{
    enum class When : uint8_t
    {
        IfChosen, // it is under way, and nothing of it is done
        IfDone,
        Always,   // from the moment on when it is chosen
    };

    StoryTask m_Task;
    When m_When;
    Gain m_Gain;
};

using enum TaskGain::When;

static constexpr int32_t kTaskBeginsFlag = 1294;

/** @brief Read as kStoryGains. The flags with which a task is chosen are those of LIB_B_Select_MainQuest in the scripts' library. */
static constexpr TaskGain kTaskGains[] = {
    { StoryTask_Mountain, IfChosen, { Flags, 1286 } },
    { StoryTask_Mountain, Always, { Flags, 727 } },
    { StoryTask_Mountain, IfDone, { Flags, 728, 738 } },
    { StoryTask_Mountain, IfDone, { Flags, 1336, 1337 } },
    { StoryTask_Mountain, IfDone, { Flags, 1292 } },
    { StoryTask_Mountain, IfDone, { Flags, 99 } },
    { StoryTask_Mountain, IfDone, { Flags, 101 } },

    { StoryTask_MountainAgain, IfChosen, { Flags, 1287 } },
    { StoryTask_MountainAgain, Always, { Flags, 739 } },
    { StoryTask_MountainAgain, Always, { Flags, 1293 } },
    { StoryTask_MountainAgain, Always, { Flags, 1335 } },
    { StoryTask_MountainAgain, Always, { Thing, 534, 1 } },
    { StoryTask_MountainAgain, IfDone, { Flags, 740, 749 } },
    { StoryTask_MountainAgain, IfDone, { Flags, 1348 } },
    { StoryTask_MountainAgain, IfDone, { Flags, 103 } },
    { StoryTask_MountainAgain, IfDone, { SnowFlags, 270 } },
    { StoryTask_MountainAgain, IfDone, { SnowFlags, 1029 } },
    { StoryTask_MountainAgain, IfDone, { Weapon, 28 } },
    { StoryTask_MountainAgain, IfDone, { CastleKey, 2 } },
    { StoryTask_MountainAgain, IfDone, { Experience, 35000 } },

    { StoryTask_Harbour, Always, { SnowFlags, 214 } },
    { StoryTask_Harbour, Always, { SnowFlags, 43, 44 } },
    { StoryTask_Harbour, IfDone, { SnowFlags, 46, 70 } },
    { StoryTask_Harbour, IfDone, { SnowFlags, 117, 118 } },
    { StoryTask_Harbour, IfDone, { SnowFlags, 171, 173 } },
    { StoryTask_Harbour, IfDone, { SnowFlags, 175, 183 } },
    { StoryTask_Harbour, IfDone, { Flags, 82 } },
    { StoryTask_Harbour, IfDone, { Experience, 35000 } },

    { StoryTask_Desert, IfChosen, { Flags, 1288 } },
    { StoryTask_Desert, Always, { Flags, 765, 768 } },
    { StoryTask_Desert, Always, { Thing, 523, 1 } },
    { StoryTask_Desert, IfDone, { Flags, 769, 775 } },
    { StoryTask_Desert, IfDone, { Flags, 784, 790 } },
    { StoryTask_Desert, IfDone, { Flags, 84 } },
    { StoryTask_Desert, IfDone, { Flags, 88 } },

    { StoryTask_DesertAgain, IfChosen, { Flags, 1289 } },
    { StoryTask_DesertAgain, IfDone, { Flags, 776, 782 } },
    { StoryTask_DesertAgain, IfDone, { Flags, 1341, 1342 } },
    { StoryTask_DesertAgain, IfDone, { Flags, 86 } },
    { StoryTask_DesertAgain, IfDone, { Weapon, 5 } },
    { StoryTask_DesertAgain, IfDone, { CastleKey, 4 } },
    { StoryTask_DesertAgain, IfDone, { Experience, 35000 } },

    { StoryTask_Forest, IfChosen, { Flags, 1291 } },
    { StoryTask_Forest, IfDone, { Flags, 825, 828 } },
    { StoryTask_Forest, IfDone, { Flags, 830 } },
    { StoryTask_Forest, IfDone, { CastleKey, 1 } },

    { StoryTask_Cliff, IfChosen, { Flags, 1290 } },
    { StoryTask_Cliff, Always, { Flags, 795, 797 } },
    { StoryTask_Cliff, Always, { Flags, 1055 } },
    { StoryTask_Cliff, Always, { Flags, 1343 } },
    { StoryTask_Cliff, Always, { Thing, 535, 1 } },
    { StoryTask_Cliff, IfDone, { Flags, 798, 807 } },
    { StoryTask_Cliff, IfDone, { Flags, 1344, 1345 } },
    { StoryTask_Cliff, IfDone, { Flags, 80 } },
    { StoryTask_Cliff, IfDone, { CastleKey, 3 } },
    { StoryTask_Cliff, IfDone, { Experience, 35000 } },
};

/** @brief The story's own flags that a chapter puts on: from the first number to the last, as far as the chapter goes. */
struct StoryLine
{
    int32_t m_First;
    int32_t m_Last;
};

/** @brief Between them are the games in two temples, the tasks with an order of their own, and numbers that no script asks for. */
static constexpr StoryLine kStoryLines[] = { { 153, kLastOfFirstHalf }, { 626, kBeforeTasks }, { 840, 843 }, { 855, 855 }, { 857, 857 } };

// ---- Which tasks can be done --------------------------------------------------------------------------------------------------------------

static constexpr StoryTasks kTaskSetCount = StoryTask_All + 1;

static constexpr bool Has(StoryTasks Done, StoryTasks Wanted) noexcept
{
    return (Done & Wanted) == Wanted;
}

std::span<const Chapter> Chapters::GetAll(void) noexcept
{
    return kChapters;
}

bool Chapters::CanBegin(StoryTasks Done, StoryTask Next) noexcept
{
    if (Has(Done, Next))
    {
        return false;
    }

    // The desert follows the harbour before there is another choice.
    if (Has(Done, StoryTask_Harbour) && !Has(Done, StoryTask_Desert))
    {
        return Next == StoryTask_Desert;
    }

    switch (Next)
    {
    case StoryTask_Mountain:
    case StoryTask_Forest:
        return true;
    case StoryTask_MountainAgain:
        return Has(Done, StoryTask_Mountain) && (Done & (StoryTask_Forest | StoryTask_Desert)) != 0;
    case StoryTask_Harbour: // the same line in the list says the cliff after the forest
        return Has(Done, StoryTask_Mountain) && (!Has(Done, StoryTask_Forest) || Has(Done, StoryTask_Cliff));
    case StoryTask_DesertAgain:
        return Has(Done, StoryTask_Desert);
    case StoryTask_Cliff:
        return Has(Done, StoryTask_Forest);
    default:
        return false;
    }
}

/** @brief A bit of a table for each set of tasks. One task makes the number of a set higher, so one way through them is enough. */
static std::array<bool, kTaskSetCount> FindPossible(void) noexcept
{
    std::array<bool, kTaskSetCount> Found = { true };

    for (StoryTasks Done = 0; Done < kTaskSetCount; ++Done)
    {
        for (int32_t Bit = 0; Found[Done] && Bit < kStoryTaskCount; ++Bit)
        {
            const auto Next = static_cast<StoryTask>(1u << Bit);

            if (Chapters::CanBegin(Done, Next))
            {
                Found[Done | Next] = true;
            }
        }
    }

    return Found;
}

bool Chapters::IsPossible(StoryTasks Done) noexcept
{
    static const std::array<bool, kTaskSetCount> s_Possible = FindPossible();

    return Done < kTaskSetCount && s_Possible[Done];
}

bool Chapters::Fits(const Chapter& Next, StoryTasks Done) noexcept
{
    return Next.m_Task != StoryTask_None ? IsPossible(Done) && CanBegin(Done, Next.m_Task) : Done == Next.m_Before;
}

StoryTasks Chapters::GetFewest(const Chapter& Next) noexcept
{
    StoryTasks Fewest = StoryTask_All;

    for (StoryTasks Done = 0; Done < kTaskSetCount; ++Done)
    {
        if (Fits(Next, Done) && std::popcount(Done) < std::popcount(Fewest))
        {
            Fewest = Done;
        }
    }

    return Fewest;
}

std::optional<StoryTasks> Chapters::Change(const Chapter& Next, StoryTasks Done, StoryTask Task) noexcept
{
    const bool WasDone = Has(Done, Task);
    std::optional<StoryTasks> Nearest;

    for (StoryTasks Other = 0; Other < kTaskSetCount; ++Other)
    {
        const bool IsOther = Has(Other, Task) != WasDone && (WasDone ? Has(Done, Other) : Has(Other, Done));

        if (IsOther && Fits(Next, Other) && (!Nearest || std::popcount(Other ^ Done) < std::popcount(*Nearest ^ Done)))
        {
            Nearest = Other;
        }
    }

    return Nearest;
}

// ---- What the player has then -------------------------------------------------------------------------------------------------------------

static void SetFlags(GameProgress& Progress, Set Which, int32_t First, int32_t Last, bool IsOn) noexcept
{
    for (int32_t Flag = First; Flag <= Last; ++Flag)
    {
        Progress.SetFlag(Which, Flag, IsOn);
    }
}

static void Give(const Gain& What, GameProgress& Progress)
{
    GameSaveData& Data = Progress.GetData();

    switch (What.m_Kind)
    {
    case Flags:
        SetFlags(Progress, Set::Game, What.m_First, What.m_Last, true);
        break;
    case FlagsOff:
        SetFlags(Progress, Set::Game, What.m_First, What.m_Last, false);
        break;
    case SnowFlags:
        SetFlags(Progress, Set::Snow, What.m_First, What.m_Last, true);
        break;
    case Thing:
        Progress.SetItemCount(What.m_First, What.m_Last);
        break;
    case Weapon:
        Progress.SetWeaponLevel(What.m_First, 0);
        break;
    case Magic:
        Progress.SetMagic(What.m_First, true);

        if (What.m_Last != Gain::kNoSlot)
        {
            Progress.SetMagicSlot(What.m_Last, What.m_First);
        }

        break;
    case Experience:
        Data.m_Experience[0] += What.m_First;
        break;
    case Money:
        Progress.AddMoney(What.m_First);
        break;
    case WhiteBook:
        Data.m_bHasWhiteBook = 1;
        break;
    case CastleKey:
        Progress.GiveCastleKey(What.m_First);
        break;
    }
}

/** @brief The next step, as the menu and the map show it. */
static void SetNextStep(const Chapter& Next, GameSaveData& Data) noexcept
{
    const auto* const pPoint = std::ranges::find(kStepPoints, static_cast<StepPlace>(Next.m_StepPlace), &StepPoint::m_Place);
    Data.m_NextStepText = Next.m_NextStepText;

    if (pPoint != std::end(kStepPoints))
    {
        Data.m_QuestPlace[0] = pPoint->m_X;
        Data.m_QuestPlace[1] = pPoint->m_Z;
    }
}

void Chapters::Begin(const Chapter& Next, StoryTasks Done, GameProgress& Progress)
{
    static constexpr int32_t kEnemiesShare = 2; // as much again from what is beaten on the way, a guess
    static constexpr int32_t kFirstMapsWeapon = 13;
    static constexpr int32_t kGrownUpModel = 2;

    const std::string Name = Progress.GetData().m_PlayerName;
    Progress.StartNewGame();
    GameSaveData& Data = Progress.GetData();
    strncpy_s(Data.m_PlayerName, Name.c_str(), _TRUNCATE);
    strncpy_s(Data.m_Phase, Next.m_pMap, _TRUNCATE);
    Data.m_Entrance = Next.m_Entrance;
    Data.m_PlayerModel = Next.m_bIsSecondHalf ? kGrownUpModel : Data.m_PlayerModel;

    for (const StoryLine& Line : kStoryLines)
    {
        SetFlags(Progress, Set::Game, Line.m_First, std::min(Line.m_Last, Next.m_LastFlag), true);
    }

    Progress.SetWeaponLevel(kFirstMapsWeapon, GameSaveData::kNone); // which it takes away again

    for (const StoryGain& Each : kStoryGains)
    {
        if (Each.m_After <= Next.m_LastFlag)
        {
            Give(Each.m_Gain, Progress);
        }
    }

    for (const TaskGain& Each : kTaskGains)
    {
        const bool IsDone = Has(Done, Each.m_Task);
        const bool IsChosen = Next.m_Task == Each.m_Task;

        if ((IsDone && Each.m_When != IfChosen) || (IsChosen && Each.m_When != IfDone))
        {
            Give(Each.m_Gain, Progress);
        }
    }

    if (Next.m_Task != StoryTask_None)
    {
        Progress.SetFlag(Set::Game, kTaskBeginsFlag, true);
    }

    Data.m_Experience[0] *= kEnemiesShare;
    SetNextStep(Next, Data);
}
