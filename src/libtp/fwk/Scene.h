#pragma once

#include <memory>
#include <vector>

#include "libtp/fwk/GameLoopTask.h"

namespace tp::fwk
{

class SceneControllerTask;

/**
 * @brief A part of the game that comes and goes as a whole: the boot, a menu. Class name and virtual functions are retail's (RTTI,
 * vtable 0x140D4E688); the names of the functions are ours. It turns the task's functions into the scene's (0x140051D00,
 * 0x140051D30, 0x140051D60, 0x140051D80, read).
 */
class SceneTask : public GameLoopTask
{
public:
    void OnStart(State) final { OnSceneStart(); }
    bool OnInitialize(State) final { return OnSceneInitialize(); }
    void OnFinalizeStart(void) final { OnSceneFinalizeStart(); }
    bool OnFinalize(void) final;

protected:
    /** @brief Slots 14 to 17. The two that return a value are called every frame until it is true. */
    virtual void OnSceneStart(void) {}
    virtual bool OnSceneInitialize(void) { return true; }
    virtual void OnSceneFinalizeStart(void) {}
    virtual bool OnSceneFinalize(void) { return true; }

    /** @brief Asks the controller to end this scene. 0x140051DD0 (read). */
    void EndScene(void);

private:
    friend class SceneControllerTask;

    SceneControllerTask* m_pController = nullptr; // +0xD8
};

/**
 * @brief Runs one scene after the other. Class name from RTTI. The scenes to come are a stack of functions that make them; retail
 * keeps type information with such a function in it, and a parameter that no scene of the boot uses.
 */
class SceneControllerTask : public GameLoopTask
{
public:
    using SceneFactory = std::unique_ptr<SceneTask> (*)(void);

    /** @brief Forgets the scenes to come, puts this one there and ends the current one. 0x140052060 (read). */
    void SetNextScene(SceneFactory Factory);

    /** @brief Ends the current scene. */
    void EndCurrentScene(void);

    /** @brief Makes the next scene when there is none. 0x140051F20 (read). */
    void OnBeginFrame(const FrameInfo& Frame) override;

private:
    friend class SceneTask;

    SceneTask* m_pCurrent = nullptr; // +0xD0; the task manager deletes it
    std::vector<SceneFactory> m_Next;
};

/** @brief The game's own scene controller. Class name from RTTI, a singleton there. */
class MainSceneController final : public SceneControllerTask
{
public:
    static MainSceneController& GetInstance(void);
};

} // namespace tp::fwk
