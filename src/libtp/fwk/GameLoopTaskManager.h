#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "libtp/fwk/GameLoopTask.h"

namespace tp::fwk
{

/**
 * @brief Moves each task through its states and runs the frame's phases over the running ones. The class name is
 * retail's (RTTI), where it is a singleton. Its intrusive lists are std::vector here; the orders are the same.
 */
class GameLoopTaskManager
{
public:
    /** @brief 0x140052800 (read at its callers). */
    static GameLoopTaskManager& GetInstance(void);

    /**
     * @brief The task starts at the next SystemUpdate. 0x14003BF10, and 0x14003BF70 for a scene controller (read).
     * @param Priority higher runs earlier; of two equal ones, the newer.
     */
    void Add(GameLoopTask& Task, int32_t Priority, bool StartsRunning, GameLoopTask::Group Group = GameLoopTask::Group::Engine);

    /** @brief The same for a task the manager deletes when it has ended. */
    void Add(std::unique_ptr<GameLoopTask> Task, int32_t Priority, bool StartsRunning, GameLoopTask::Group Group);

    /** @brief Ends a task with the next SystemUpdate, unless it is ending already. Read where it is inlined, 0x140051DD0. */
    void RequestFinalize(GameLoopTask& Task) noexcept;

    /** @brief One step of every task's state. 0x14003C2E0 (read). */
    void SystemUpdate(void);

    /** @brief The phases, in the order of the frame. 0x14003C730, C7F0, C8B0, C970, CA30, CAF0 (read). */
    void RunOnBeginFrame(const FrameInfo& Frame) { ForEachTask(&GameLoopTask::OnBeginFrame, Frame); }
    void RunOnPreUpdate(const FrameInfo& Frame) { ForEachTask(&GameLoopTask::OnPreUpdate, Frame); }
    void RunOnUpdate(const FrameInfo& Frame) { ForEachTask(&GameLoopTask::OnUpdate, Frame); }
    void RunOnPostUpdate(const FrameInfo& Frame) { ForEachTask(&GameLoopTask::OnPostUpdate, Frame); }
    void RunOnDrawUpdate(const FrameInfo& Frame) { ForEachTask(&GameLoopTask::OnDrawUpdate, Frame); }
    void RunOnEndFrame(const FrameInfo& Frame) { ForEachTask(&GameLoopTask::OnEndFrame, Frame); }

    /**
     * @brief Ends every task, the highest group first, and forgets them. 0x14003BFD0 (read).
     * @return false when a task would not end in time; retail gives each later group one more second.
     */
    bool Finalize(int64_t TimeoutMs);

private:
    using TaskList = std::vector<GameLoopTask*>;
    using Phase = void (GameLoopTask::*)(const FrameInfo&);

    void ForEachTask(Phase Function, const FrameInfo& Frame);
    void EnterState(GameLoopTask& Task, GameLoopTask::State State);
    bool FinalizeGroups(uint32_t FirstGroup, uint32_t LastGroup, uint64_t DeadlineMs);
    static void InsertByPriority(TaskList& List, GameLoopTask& Task);

    TaskList m_Tasks; // every task, in the order it was added
    TaskList m_Finalizing;
    TaskList m_Running;
    TaskList m_Paused;
};

} // namespace tp::fwk
