#pragma once

#include <memory>
#include <vector>

#include "wwise/CAkPBI.h"
#include "wwise/CAkPlayingMgr.h"

/** @brief All sounds that are playing. After Wwise's class of that name, whose list is at 0x1452293C8 (0x1409C5650, read). */
class CAkURenderer
{
public:
    explicit CAkURenderer(CAkPlayingMgr& PlayingMgr) noexcept : m_PlayingMgr(PlayingMgr) {}
    ~CAkURenderer(void) { Clear(); }

    CAkURenderer(const CAkURenderer&) = delete;
    CAkURenderer& operator=(const CAkURenderer&) = delete;

    CAkPBI& Add(std::unique_ptr<CAkPBI> Sound);

    /** @brief Stop, pause or resume, for what matches. */
    void Execute(const AkActionParams& Params, uint32_t Tick);

    /** @brief One tick of everything, two channels, in place of what is in Output. */
    void Render(float* Output, uint32_t Tick);

    /** @brief Ends everything at once and tells who waits for it. */
    void Clear(void);

    size_t GetCount(void) const noexcept { return m_Sounds.size(); }

private:
    CAkPlayingMgr& m_PlayingMgr;
    std::vector<std::unique_ptr<CAkPBI>> m_Sounds;
};
