#pragma once

#include <cstdint>

#include "libtp/fwk/GameLoopTask.h"
#include "libtp/fwk/Win32Application.h"

/**
 * @brief NieR Replicant's application. Class name and virtual functions are retail's (RTTI, vtable 0x140AC7C58).
 */
class GameApplication : public tp::fwk::Win32::Application
{
public:
    /** @brief Turns on Direct3D's own checks. Ours; set it before Run. */
    void SetDebugLayer(bool IsOn) noexcept { m_bDebugLayer = IsOn; }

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
    void SetBootFinished(void) noexcept { m_bBootFinished = true; }

    /** @brief The last frame's lists are replayed and its picture is not shown yet. Ours, for the programs built on this class. */
    virtual void OnFrameRendered(void) {}

private:
    bool InitializeSystems(const tp::fwk::Win32::LaunchParams& Params);
    void RunFrame(void);

    static constexpr int32_t kDefaultWidth = 1920;
    static constexpr int32_t kDefaultHeight = 1080;

    bool m_bBootFinished = false; // +0x328
    bool m_bDebugLayer = false;
    int64_t m_LastTime = 0;
    tp::fwk::FrameInfo m_Frame;
};
