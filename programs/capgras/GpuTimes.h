#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "libtp/rhi/EventTimer.h"

namespace tp::rhi
{
class Device;
}

/**
 * @brief Measures how long the GPU works on a frame and on its named ranges, and writes a table with commas. Ours.
 *
 * The first half of the frames is for the shaders to be made and for the exposure to settle. The next quarter says how much work each range
 * is, the last one how long it all takes with the waits in between.
 */
class GpuTimes
{
public:
    /** @brief An empty Path measures nothing. */
    GpuTimes(std::string Path, uint64_t FrameCount) : m_Path(std::move(Path)), m_FrameCount(FrameCount) {}

    /** @brief After each frame, while the queue is idle. */
    void Update(tp::rhi::Device& Device, uint64_t DrawnFrames);

    bool HasFailed(void) const noexcept { return m_bHasFailed; }

private:
    void Start(tp::rhi::Device& Device, tp::rhi::EventTimer::Kind What, std::optional<tp::rhi::EventTimer>& Timer);
    bool Write(const tp::rhi::Device& Device) const;

    std::string m_Path;
    uint64_t m_FrameCount;
    std::optional<tp::rhi::EventTimer> m_Work;
    std::optional<tp::rhi::EventTimer> m_AsRun;
    bool m_bIsDone = false;
    bool m_bHasFailed = false;
};
