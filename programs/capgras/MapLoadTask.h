#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "libtp/fwk/GameLoopTask.h"

/**
 * @brief Brings maps, one after the other, and says what is in them. Ours: nothing draws a map yet, so this is how loading is tried out.
 */
class MapLoadTask final : public tp::fwk::GameLoopTask
{
public:
    /** @param MapNames as the scripts give them, in any case: "a_mount_field_01". */
    explicit MapLoadTask(std::vector<std::string> MapNames);

    void OnUpdate(const tp::fwk::FrameInfo& Frame) override;

    /** @brief Whether every map has come and gone. */
    bool IsDone(void) const noexcept { return m_bIsDone; }
    bool HasFailed(void) const noexcept { return m_bHasFailed; }

private:
    void Report(void) const;

    std::vector<std::string> m_MapNames;
    size_t m_Next = 0;
    float m_Seconds = 0.0f;
    bool m_bIsDone = false;
    bool m_bHasFailed = false;
};
