#include "wwise/CAkLEngine.h"

#include <algorithm>
#include <numbers>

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
