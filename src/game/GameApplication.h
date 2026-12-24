#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "game/ActorTask.h"
#include "game/TaskResource.h"
#include "libtp/fwk/GameLoopTask.h"
#include "libtp/fwk/Win32Application.h"
#include "libtp/res/ResourcePack.h"

/**
 * @brief NieR Replicant's application. Class name and virtual functions are retail's (RTTI, vtable 0x140AC7C58).
 */
class GameApplication : public tp::fwk::Win32::Application
{
public:
    /** @brief Whether long frames count as long as they were. _SetRealTimePassSecFlag, with 0x140069200 (read). */
    static void SetRealTime(bool Value) noexcept { s_bIsRealTime = Value; }

    /** @brief Where the game is, ending in a slash. Ours: retail has only its working folder, which is the default. */
    void SetGameFolder(std::string Folder) { m_GameFolder = std::move(Folder); }

    /**
     * @brief SceneBoot is done: ends the boot loop and adds the tasks of the running game. 0x14007C8A0 (read).
     * @param Resident the pack with the engine's own textures and shaders, which the renderer keeps.
     */
    static void OnBootFinished(const tp::fnd::SharedHandle<tp::res::ResourcePack>& Resident);

    /** @brief Turns on Direct3D's own checks. Ours; set it before Run. */
    void SetDebugLayer(bool IsOn) noexcept { m_bDebugLayer = IsOn; }

    /** @brief Ours, for tests; set it before Run. */
    void SetSound(bool IsOn) noexcept { m_bHasSound = IsOn; }

    /** @brief How many seconds each frame counts, one after the other and from the front again, and not the clock. Ours, for tests. */
    void SetFrameTimes(std::vector<float> Seconds) { m_FrameTimes = std::move(Seconds); }

protected:
    /** @brief Slot 0, 0x140069040 (read): Steam, the data folder, 1920 x 1080 and the title. */
    bool OnInitialize(tp::fwk::Win32::LaunchParams& Params) override;

    /** @brief Slot 1, 0x140068E80 (read): every system, the first tasks, then frames without a picture until the boot is done. */
    bool OnWindowCreated(const tp::fwk::Win32::LaunchParams& Params) override;

    /** @brief Slot 2, 0x140067F50 (read). */
    void GameMain(void) override;

    /** @brief Slot 4, 0x140068DC0 (read): ends the tasks, then the systems. */
    void OnFinalize(void) override;

    /** @brief Slot 3, 0x1400B12F0 (read): ends the boot loop. */
    virtual void SetBootFinished(void) noexcept { m_bBootFinished = true; }

    /** @brief The place of retail's TaskAppRender, for the programs built on this class. Ours. */
    virtual void AddRenderTask(const tp::fnd::SharedHandle<tp::res::ResourcePack>&) {}

    /** @brief Reads the devices, once a frame. Retail does it in 0x140406210; programs may give an input of their own instead. */
    virtual void UpdateInput(float DeltaSeconds);
    void ShakePad(float DeltaSeconds);
    static bool s_bIsRealTime; // 0x1415AFD42

    /** @brief The last frame's lists are replayed and its picture is not shown yet. Ours, for the programs built on this class. */
    virtual void OnFrameRendered(void) {}

private:
    bool InitializeSystems(const tp::fwk::Win32::LaunchParams& Params);
    void AddFirstTasks(void);
    void RunFrame(void);

    static constexpr int32_t kDefaultWidth = 1920;
    static constexpr int32_t kDefaultHeight = 1080;

    static GameApplication* s_pInstance; // 0x1417B8DF8

    std::string m_GameFolder;
    TaskResource m_TaskResource;
    ActorTask m_ActorTask;
    bool m_bBootFinished = false; // +0x328
    bool m_bDebugLayer = false;
    bool m_bHasSound = true;
    int64_t m_LastTime = 0;
    std::vector<float> m_FrameTimes; // empty: by the clock
    size_t m_FrameTimesUsed = 0;
    tp::fwk::FrameInfo m_Frame;
};
