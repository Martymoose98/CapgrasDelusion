#pragma once

#include "libtp/fwk/GameLoopTask.h"

/** @brief Moves the resource loader on, once a frame. Class name and functions from RTTI (vtable 0x140AC13F0). */
class TaskResource final : public tp::fwk::GameLoopTask
{
public:
    /** @brief 0x14007CCD0 (read). */
    bool OnInitialize(State Next) override;

    /** @brief 0x14007CD10 (read). */
    void OnEndFrame(const tp::fwk::FrameInfo& Frame) override;
};
