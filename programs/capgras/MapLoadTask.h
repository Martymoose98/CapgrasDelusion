#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "libtp/fwk/GameLoopTask.h"

/**
 * @brief Brings maps, one after the other, and says what is in them. Ours, to try out loading; LevelViewTask shows one.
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

    /** @brief How many meshes each group has, and whether the level's places for characters and objects have a floor under them. */
    static void ReportCollision(void);

    /** @brief Makes the pipelines of all materials of the map for all passes, and says for how many there is none. */
    static void ReportMaterials(void);

    std::vector<std::string> m_MapNames;
    size_t m_Next = 0;
    float m_Seconds = 0.0f;
    bool m_bIsDone = false;
    bool m_bHasFailed = false;
};
