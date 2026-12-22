#include "libtp/fwk/GameLoopTaskManager.h"

#include <algorithm>

#include <Windows.h>

namespace tp::fwk
{

static constexpr uint64_t kExtraTimeMs = 1000; // for each later group (0x14003BFD0)

GameLoopTaskManager& GameLoopTaskManager::GetInstance(void)
{
    static GameLoopTaskManager s_Instance;

    return s_Instance;
}

void GameLoopTaskManager::Add(GameLoopTask& Task, int32_t Priority, bool StartsRunning, GameLoopTask::Group Group)
{
    Task.m_Group = Group;
    Task.m_State = GameLoopTask::State::Created;
    Task.m_NextState = StartsRunning ? GameLoopTask::State::Running : GameLoopTask::State::Paused;
    Task.m_Priority = Priority;

    m_Tasks.push_back(&Task);
}

void GameLoopTaskManager::Add(std::unique_ptr<GameLoopTask> Task, int32_t Priority, bool StartsRunning, GameLoopTask::Group Group)
{
    Task->m_bAutoDelete = true;
    Add(*Task.release(), Priority, StartsRunning, Group);
}

void GameLoopTaskManager::RequestFinalize(GameLoopTask& Task) noexcept
{
    const GameLoopTask::State Now = Task.m_State;
    const bool IsEnding = Now == GameLoopTask::State::Finalizing || Now == GameLoopTask::State::Finalized_maybe ||
                          Now == GameLoopTask::State::Dead;

    if (!IsEnding)
    {
        Task.m_NextState = GameLoopTask::State::Finalizing;
    }
}

/** @brief In front of the first task whose priority is not higher. 0x14003C5F0 (read). */
void GameLoopTaskManager::InsertByPriority(TaskList& List, GameLoopTask& Task)
{
    const auto IsNotHigher = [&Task](const GameLoopTask* Other) { return Other->m_Priority <= Task.m_Priority; };

    List.insert(std::find_if(List.begin(), List.end(), IsNotHigher), &Task);
}

/** @brief Puts the task into the one list its state asks for. */
void GameLoopTaskManager::EnterState(GameLoopTask& Task, GameLoopTask::State State)
{
    std::erase(m_Running, &Task);
    std::erase(m_Paused, &Task);

    Task.m_State = State;
    Task.m_NextState = GameLoopTask::State::None;

    if (State == GameLoopTask::State::Running)
    {
        InsertByPriority(m_Running, Task);
    }
    else if (State == GameLoopTask::State::Paused)
    {
        InsertByPriority(m_Paused, Task);
    }
    else if (State == GameLoopTask::State::Finalizing)
    {
        m_Finalizing.push_back(&Task);
    }
}

void GameLoopTaskManager::SystemUpdate(void)
{
    using State = GameLoopTask::State;

    // By index: a task may add another one from inside these calls.
    for (size_t Index = 0; Index < m_Tasks.size(); ++Index)
    {
        GameLoopTask& Task = *m_Tasks[Index];

        if (Task.m_State == State::Created)
        {
            Task.OnStart(Task.m_NextState);
            Task.m_State = State::Initializing;
        }

        if (Task.m_State == State::Initializing)
        {
            if (Task.OnInitialize(Task.m_NextState))
            {
                EnterState(Task, Task.m_NextState);
            }

            continue;
        }

        const State Next = Task.m_NextState;

        if (Task.m_State == State::Finalizing || Task.m_State == State::Dead || Next == State::None)
        {
            continue;
        }

        if (Task.m_State == Next)
        {
            Task.m_NextState = State::None;
        }
        else if (Next == State::Running)
        {
            EnterState(Task, Next);
            Task.OnResume();
        }
        else if (Next == State::Paused)
        {
            EnterState(Task, Next);
            Task.OnPause();
        }
        else if (Next == State::Finalizing)
        {
            EnterState(Task, Next);
        }
    }

    for (size_t Index = 0; Index < m_Finalizing.size();)
    {
        GameLoopTask& Task = *m_Finalizing[Index];

        if (Task.m_State == State::Finalizing)
        {
            Task.OnFinalizeStart();
            Task.m_State = State::Finalized_maybe;
        }

        // Retail also waits here until a second list of the task (+0xB0) is empty; nothing fills one yet.
        if (Task.OnFinalize())
        {
            Task.m_State = State::Dead;
            m_Finalizing.erase(m_Finalizing.begin() + static_cast<ptrdiff_t>(Index));

            if (Task.m_bAutoDelete)
            {
                std::erase(m_Tasks, &Task);
                delete &Task;
            }
        }
        else
        {
            ++Index;
        }
    }
}

/** @brief 0x14003C660 (read). Retail walks the list while tasks run, so ours takes no copy either. */
void GameLoopTaskManager::ForEachTask(Phase Function, const FrameInfo& Frame)
{
    for (size_t Index = 0; Index < m_Running.size(); ++Index)
    {
        (m_Running[Index]->*Function)(Frame);
    }
}

bool GameLoopTaskManager::FinalizeGroups(uint32_t FirstGroup, uint32_t LastGroup, uint64_t DeadlineMs)
{
    using State = GameLoopTask::State;

    const auto IsInGroups = [FirstGroup, LastGroup](const GameLoopTask* Task)
    {
        const uint32_t Group = static_cast<uint32_t>(Task->m_Group);

        return Group >= FirstGroup && Group <= LastGroup;
    };

    for (GameLoopTask* Task : m_Tasks)
    {
        if (IsInGroups(Task))
        {
            RequestFinalize(*Task);
        }
    }

    const auto IsAlive = [&IsInGroups](const GameLoopTask* Task) { return IsInGroups(Task) && Task->m_State != State::Dead; };

    while (true)
    {
        SystemUpdate();

        if (std::none_of(m_Tasks.begin(), m_Tasks.end(), IsAlive))
        {
            return true;
        }

        if (GetTickCount64() > DeadlineMs)
        {
            return false;
        }

        Sleep(0); // ours: retail spins
    }
}

bool GameLoopTaskManager::Finalize(int64_t TimeoutMs)
{
    static constexpr uint32_t kEngine = static_cast<uint32_t>(GameLoopTask::Group::Engine);
    static constexpr uint32_t kUnknown1 = static_cast<uint32_t>(GameLoopTask::Group::Unknown1);
    static constexpr uint32_t kGame = static_cast<uint32_t>(GameLoopTask::Group::Game);
    static constexpr uint32_t kLast = static_cast<uint32_t>(GameLoopTask::Group::Unknown4);

    uint64_t DeadlineMs = GetTickCount64() + static_cast<uint64_t>(TimeoutMs);

    if (!FinalizeGroups(kGame, kLast, DeadlineMs))
    {
        DeadlineMs += kExtraTimeMs;
    }

    if (!FinalizeGroups(kUnknown1, kUnknown1, DeadlineMs))
    {
        DeadlineMs += kExtraTimeMs;
    }

    const bool AllEnded = FinalizeGroups(kEngine, kEngine, DeadlineMs);
    m_Tasks.clear();

    return AllEnded;
}

} // namespace tp::fwk
