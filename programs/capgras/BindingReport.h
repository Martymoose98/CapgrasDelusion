#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "libtp/rhi/BindingAudit.h"

namespace tp::rhi
{
class Device;
}

/**
 * @brief Looks at every draw of a run for what its shaders ask for and do not get, and writes a table with commas. Ours. Behind the option
 * --check-bindings; it needs --frames, and the table is about what those frames have shown.
 */
class BindingReport
{
public:
    /** @brief An empty Path looks at nothing. */
    BindingReport(std::string Path, uint64_t FrameCount) : m_Path(std::move(Path)), m_FrameCount(FrameCount) {}

    /** @brief After each frame, while the queue is idle. */
    void Update(tp::rhi::Device& Device, uint64_t DrawnFrames);

    bool HasFailed(void) const noexcept { return m_bHasFailed; }

private:
    bool Write(void) const;

    std::string m_Path;
    uint64_t m_FrameCount;
    std::optional<tp::rhi::BindingAudit> m_Audit;
    bool m_bIsDone = false;
    bool m_bHasFailed = false;
};
