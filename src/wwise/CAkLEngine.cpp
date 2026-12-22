#include "wwise/CAkLEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

float AkDecibelsToGain(float Decibels) noexcept
{
    static constexpr float kDecibelsPerDecade = 20.0f;

    return std::pow(10.0f, Decibels / kDecibelsPerDecade);
}

void AkMixInto(float* Output, const AkPcm& Source, int64_t SourceStart, int64_t FrameCount, float Gain, float GainStep)
{
    static constexpr float kMiddleToSide = std::numbers::sqrt2_v<float> / 2.0f;

    const int64_t From = std::max<int64_t>(-SourceStart, 0);
    const int64_t To = std::min(FrameCount, static_cast<int64_t>(Source.GetFrameCount()) - SourceStart);
    const bool IsMono = Source.m_ChannelCount == 1;

    for (int64_t Frame = From; Frame < To; ++Frame)
    {
        const float* Input = Source.m_Samples.data() + (SourceStart + Frame) * Source.m_ChannelCount;
        const float FrameGain = (Gain + GainStep * static_cast<float>(Frame)) * (IsMono ? kMiddleToSide : 1.0f);

        Output[Frame * kAkOutputChannels] += Input[0] * FrameGain;
        Output[Frame * kAkOutputChannels + 1] += Input[IsMono ? 0 : 1] * FrameGain;
    }
}

void CAkLEngine::PlaySound(std::shared_ptr<const AkPcm> Pcm, float Gain)
{
    const std::lock_guard Lock(m_Mutex);
    m_Voices.push_back({ std::move(Pcm), 0, Gain });
}

void CAkLEngine::PlayMusic(std::unique_ptr<CAkMusicRenderer> Music)
{
    const std::lock_guard Lock(m_Mutex);
    m_Music = std::move(Music);
    m_MusicGain = 1.0f;
    m_MusicFadePerFrame = 0.0f;
}

void CAkLEngine::FadeOutMusic(float Seconds)
{
    const std::lock_guard Lock(m_Mutex);
    m_MusicFadePerFrame = 1.0f / std::max(Seconds * static_cast<float>(kAkSampleRate), 1.0f);
}

void CAkLEngine::Render(float* Output, uint32_t FrameCount)
{
    const std::lock_guard Lock(m_Mutex);
    std::fill_n(Output, size_t{ FrameCount } * kAkOutputChannels, 0.0f);

    for (Voice& Playing : m_Voices)
    {
        AkMixInto(Output, *Playing.m_Pcm, Playing.m_Position, FrameCount, Playing.m_Gain, 0.0f);
        Playing.m_Position += FrameCount;
    }

    std::erase_if(m_Voices,
                  [](const Voice& Playing) { return Playing.m_Position >= static_cast<int64_t>(Playing.m_Pcm->GetFrameCount()); });

    if (m_Music)
    {
        const float NextGain = std::max(m_MusicGain - m_MusicFadePerFrame * static_cast<float>(FrameCount), 0.0f);
        const bool IsPlaying = m_Music->Render(Output, FrameCount, m_MusicGain, NextGain);
        m_MusicGain = NextGain;

        if (!IsPlaying || NextGain == 0.0f)
        {
            m_Music.reset();
        }
    }
}

bool CAkLEngine::IsSilent(void) const
{
    const std::lock_guard Lock(m_Mutex);

    return m_Voices.empty() && !m_Music;
}
