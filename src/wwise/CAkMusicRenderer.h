#pragma once

#include <memory>
#include <vector>

#include "wwise/CAkMusicCtx.h"
#include "wwise/CAkPlayingMgr.h"

/** @brief All music that is playing. After Wwise's class of that name, whose list is at 0x145229680 (0x140A2D060 to 0x140A2E3D0, read). */
class CAkMusicRenderer
{
public:
    CAkMusicRenderer(CAkMusicHost& Host, CAkPlayingMgr& PlayingMgr) noexcept : m_Host(Host), m_PlayingMgr(PlayingMgr) {}
    ~CAkMusicRenderer(void) { Clear(); }

    CAkMusicRenderer(const CAkMusicRenderer&) = delete;
    CAkMusicRenderer& operator=(const CAkMusicRenderer&) = delete;

    /**
     * @brief Starts a node of the music with the next tick. False when there is nothing to start. 0x140A39EF0 (read).
     *
     * Differs from retail on purpose: a fade of the event's begins at once, and not with the first sound (0x140A2F930).
     */
    bool Play(const CAkMusicNode& Node, const AkPlayParams& Params);

    /** @brief Stop, pause or resume, for what matches. 0x140A2E3D0, 0x140A2D730 and 0x140A2DF90 (read). */
    void Execute(const AkActionParams& Params);

    /** @brief A state or a switch has changed. @param ObjectId kAkInvalidGameObject for all */
    void SetGroup(bool IsState, uint32_t GroupId, uint32_t Value, AkGameObjectId ObjectId);

    /** @brief One tick: decides what is to be heard in it, and starts it. 0x140A2FE10 (read). */
    void PerformNextFrame(void);

    /** @brief Forgets everything and tells who waits for it. */
    void Clear(void);

    size_t GetCount(void) const noexcept { return m_Playing.size(); }

private:
    struct Music
    {
        CAkMatrixSequencer m_Sequencer;
        std::unique_ptr<CAkMatrixAwareCtx> m_Ctx;
    };

    CAkMusicHost& m_Host;
    CAkPlayingMgr& m_PlayingMgr;
    std::vector<std::unique_ptr<Music>> m_Playing;
};
