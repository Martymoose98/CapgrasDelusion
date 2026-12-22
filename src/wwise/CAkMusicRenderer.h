#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "wwise/AkMedia.h"
#include "wwise/AkTypes.h"
#include "wwise/CAkResampler.h"

/** @brief A stretch of a file inside a segment; frames of the output. */
struct AkMusicClip
{
    std::shared_ptr<const AkMedia> m_Media;
    int64_t m_Start = 0; // from the segment's entry on; negative for what lies before it
    int64_t m_SourceStart = 0;
    int64_t m_Length = 0;
    float m_Gain = 1.0f;
};

/** @brief A segment with its files. The next one begins where it is left, while its clips may sound on. */
struct AkMusicPart
{
    std::vector<AkMusicClip> m_Clips;
    int64_t m_Duration = 0;
};

/** @brief The order in which parts are played: a tree of groups, each played a number of times. */
struct AkMusicStep
{
    size_t m_Part = 0;                   // for a step without children
    uint32_t m_LoopCount = 1;            // 0: forever
    std::vector<AkMusicStep> m_Children; // one after the other
};

/**
 * @brief Plays a playlist without gaps: every part starts on the frame where the one before it is left. After Wwise's class of that name;
 * its transitions between playlists are not built.
 */
class CAkMusicRenderer final : public CAkVPLSrc
{
public:
    CAkMusicRenderer(std::vector<AkMusicPart> Parts, AkMusicStep Order);

    /** @brief When all files are there, so that no part comes late. */
    bool IsReady(void) const override;
    uint32_t GetChannelCount(void) override { return kAkOutputChannels; }
    uint32_t GetSampleRate(void) override { return kAkSampleRate; }
    uint32_t Read(float* Output, uint32_t FrameCount) override;
    bool IsOver(void) const override { return m_bIsOver && m_Playing.empty(); }

private:
    /** @brief Where the playlist stands on one level of its tree. */
    struct Cursor
    {
        const AkMusicStep* m_pStep;
        size_t m_Child = 0;
        uint32_t m_Played = 0;
    };

    struct Instance
    {
        const AkMusicPart* m_pPart;
        int64_t m_Start;                                       // on the renderer's own clock
        std::vector<std::unique_ptr<AkSampleReader>> m_Readers; // one per clip, from the moment it is heard
    };

    /** @brief The next part, or null at the end of the playlist. */
    const AkMusicPart* TakeNext(void);

    std::vector<AkMusicPart> m_Parts;
    AkMusicStep m_Order;
    std::vector<Cursor> m_Cursors;
    std::vector<Instance> m_Playing;
    int64_t m_Clock = 0;
    int64_t m_NextStart = 0;
    bool m_bIsOver = false;
    std::vector<float> m_Samples; // of one clip
};
