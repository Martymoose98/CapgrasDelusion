#pragma once

#include "libtp/fwk/GameLoopTask.h"

/** @brief Runs libtp's actors through the frame. Class name and functions from RTTI (vtable 0x140AC1158). */
class ActorTask final : public tp::fwk::GameLoopTask
{
public:
    static constexpr int32_t kPriority = 112; // 0x14007C8A0

    /** @brief 0x14007C420 (read): the groups. */
    bool OnInitialize(State Next) override;

    /** @brief 0x14007C5B0 (read). */
    bool OnFinalize(void) override;

    /** @brief 0x14007C630, 0x14007C670, 0x14007C610, 0x14007C5D0 and 0x14007C5F0 (read). */
    void OnPreUpdate(const tp::fwk::FrameInfo& Frame) override;
    void OnUpdate(const tp::fwk::FrameInfo& Frame) override;
    void OnPostUpdate(const tp::fwk::FrameInfo& Frame) override;
    void OnDrawUpdate(const tp::fwk::FrameInfo& Frame) override;
    void OnEndFrame(const tp::fwk::FrameInfo& Frame) override;
};
