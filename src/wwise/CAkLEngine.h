#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

#include "wwise/AkVorbisDecoder.h"
#include "wwise/CAkMusicRenderer.h"

static constexpr uint32_t kAkOutputChannels = 2;
static constexpr uint32_t kAkSampleRate = 48000;

/** @brief A volume in decibels as a factor. */
float AkDecibelsToGain(float Decibels) noexcept;

/**
 * @brief Adds FrameCount frames of a sound, from SourceStart on, to a stretch of the output. One channel goes to both sides at -3 dB,
 * as the engine's own mix from a middle speaker to two does.
 * @param GainStep is added to the gain with every frame
 */
void AkMixInto(float* Output, const AkPcm& Source, int64_t SourceStart, int64_t FrameCount, float Gain, float GainStep);

/** @brief The lower engine: what is playing, mixed into one stream. After Wwise's class of that name. */
class CAkLEngine
{
public:
    void PlaySound(std::shared_ptr<const AkPcm> Pcm, float Gain);

    /** @brief In place of any other music, which stops at once. */
    void PlayMusic(std::unique_ptr<CAkMusicRenderer> Music);

    void FadeOutMusic(float Seconds);

    /** @brief The next frames, two channels woven together. */
    void Render(float* Output, uint32_t FrameCount);

    bool IsSilent(void) const;

private:
    struct Voice
    {
        std::shared_ptr<const AkPcm> m_Pcm;
        int64_t m_Position = 0;
        float m_Gain = 1.0f;
    };

    mutable std::mutex m_Mutex;
    std::vector<Voice> m_Voices;
    std::unique_ptr<CAkMusicRenderer> m_Music;
    float m_MusicGain = 1.0f;
    float m_MusicFadePerFrame = 0.0f;
};
