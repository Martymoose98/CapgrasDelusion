#pragma once

#include <cstdint>

namespace tp::fwk
{

/** @brief What the six frame phases hand to every task. Retail's layout is not read yet; these are ours. */
struct FrameInfo
{
    uint64_t m_Index = 0;
    float m_DeltaSeconds = 0.0f;
};

/**
 * @brief Something the game loop drives. Class name and the 14 virtual functions are retail's (RTTI, vtable 0x140AC10E0), and so
 * are the phase names (their markers). The other names are ours, from what GameLoopTaskManager::SystemUpdate does with them.
 */
class GameLoopTask
{
public:
    enum class State : uint32_t
    {
        Created = 0,
        Initializing = 1,
        Running = 2,
        Paused = 3,
        Finalizing = 4,
        Finalized_maybe = 5, // waits until OnFinalize agrees
        Dead = 6,
        None = 7, // no change asked for
    };

    /** @brief The order in which the manager ends tasks: the highest group first. The names are ours. */
    enum class Group : uint32_t
    {
        Engine = 0, // there from the start: sound, resources
        Unknown1 = 1,
        Game = 2, // the scenes, and what the end of the boot adds
        Unknown4 = 4,
    };

    GameLoopTask(void) = default;
    virtual ~GameLoopTask(void) = default;

    GameLoopTask(const GameLoopTask&) = delete;
    GameLoopTask& operator=(const GameLoopTask&) = delete;

    virtual void OnResume(void) {}
    virtual void OnPause(void) {}
    virtual void OnStart(State) {}

    /** @brief Called every frame until it returns true. */
    virtual bool OnInitialize(State) { return true; }
    virtual void OnFinalizeStart(void) {}

    /** @brief Called every frame until it returns true. */
    virtual bool OnFinalize(void) { return true; }

    virtual void OnBeginFrame(const FrameInfo&) {}
    virtual void OnPreUpdate(const FrameInfo&) {}
    virtual void OnUpdate(const FrameInfo&) {}
    virtual void OnPostUpdate(const FrameInfo&) {}
    virtual void OnDrawUpdate(const FrameInfo&) {}
    virtual void OnEndFrame(const FrameInfo&) {}

private:
    friend class GameLoopTaskManager;

    Group m_Group = Group::Engine;
    bool m_bAutoDelete = false; // +0x98
    State m_State = State::Created;
    State m_NextState = State::None;
    int32_t m_Priority = 0;
};

} // namespace tp::fwk
