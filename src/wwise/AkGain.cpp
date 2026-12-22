#include "wwise/AkGain.h"

#include <cmath>

void AkApplyGain(std::span<float* const> Channels, uint32_t FrameCount, float From, float To) noexcept
{
    if (From == To && To == 1.0f)
    {
        return;
    }

    for (float* const Samples : Channels)
    {
        AkRamp Gain(From, To, FrameCount);

        for (uint32_t Frame = 0; Frame < FrameCount; ++Frame)
        {
            Samples[Frame] *= Gain.Next();
        }
    }
}

float AkGetOutputGain(float Decibels) noexcept
{
    static constexpr float kDecadesPerDecibel = 0.05f;

    return std::pow(10.0f, Decibels * kDecadesPerDecibel);
}
