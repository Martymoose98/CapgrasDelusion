#pragma once

#include <cstdint>
#include <optional>
#include <span>

class GameProgress;

/**
 * @brief The tasks of the second half that the player takes in an order of their own, called by where they lead. A bit each, so that a
 * number says which of them are done.
 */
enum StoryTask : uint32_t
{
    StoryTask_None = 0,
    StoryTask_Mountain = 1 << 0,
    StoryTask_MountainAgain = 1 << 1,
    StoryTask_Harbour = 1 << 2,
    StoryTask_Desert = 1 << 3,
    StoryTask_DesertAgain = 1 << 4,
    StoryTask_Forest = 1 << 5,
    StoryTask_Cliff = 1 << 6,
    StoryTask_All = (1 << 7) - 1,
};

using StoryTasks = uint32_t;

static constexpr int32_t kStoryTaskCount = 7;

/** @brief A place in the story where a game can begin. */
struct Chapter
{
    int32_t m_TitleText;    // what the game itself calls this part of its story, or 0: then it goes by its place
    int32_t m_PlaceText;    // the name of where it leads, among the texts that all maps share, or 0
    const char* m_pMap;     // where the player comes in,
    int32_t m_Entrance;     // and at which point
    int32_t m_LastFlag;     // of the story's own flags, which go on one after the other
    int32_t m_NextStepText; // what the player is to do, 0 for nothing
    int32_t m_StepPlace;    // where: the number that the scripts have for a place on the map of the world
    StoryTasks m_Before;    // the tasks that are over by then, for a chapter after them
    StoryTask m_Task;       // that it begins, or none
    bool m_bIsSecondHalf;
};

/**
 * @brief The chapters: a game that begins further on, with what a player has by then. Ours; retail has nothing like it. Only its developers
 * could begin anywhere, with functions in the scripts of the maps that put on all flags of the story up to a point (read), and what is on
 * here comes from the same scripts, function by function. How strong a player is by then depends on how they play, and is a guess.
 */
class Chapters
{
public:
    static std::span<const Chapter> GetAll(void) noexcept;

    /**
     * @brief Whether the game would offer a task to a player who has done these. In LIB_EID3900_SELECTION_START of the scripts' library
     * (read), but for two that are inferred from it: the desert follows the harbour at once, and the mountain is offered again only after
     * another task.
     */
    static bool CanBegin(StoryTasks Done, StoryTask Next) noexcept;

    /** @brief Whether there is an order in which just these tasks can be done. */
    static bool IsPossible(StoryTasks Done) noexcept;

    /** @brief Whether this chapter can begin when just these tasks are done. */
    static bool Fits(const Chapter& Next, StoryTasks Done) noexcept;

    /** @brief The fewest tasks that must be done before this chapter. */
    static StoryTasks GetFewest(const Chapter& Next) noexcept;

    /**
     * @brief The other answer to whether a task is done before a chapter. What it needs is then done as well, and what needs it is not.
     * @return nothing if there is no other answer
     */
    static std::optional<StoryTasks> Change(const Chapter& Next, StoryTasks Done, StoryTask Task) noexcept;

    /** @brief A new game that begins there. The name of the player stays. */
    static void Begin(const Chapter& Next, StoryTasks Done, GameProgress& Progress);
};
