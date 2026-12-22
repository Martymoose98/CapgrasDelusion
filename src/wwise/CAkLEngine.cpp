#include "wwise/CAkLEngine.h"

#include <numbers>

/** @brief How loud a channel is on the two sides. */
struct SidePair
{
    float m_Left;
    float m_Right;
};

/** @brief The channels in the order the decoder gives them. */
static const SidePair* GetSides(uint32_t ChannelCount) noexcept
{
    static constexpr float kHalfPower = std::numbers::sqrt2_v<float> / 2.0f;

    static constexpr SidePair kMono[] = { { kHalfPower, kHalfPower } };
    static constexpr SidePair kStereo[] = { { 1.0f, 0.0f }, { 0.0f, 1.0f } };
    static constexpr SidePair kSurround[] = { { 1.0f, 0.0f }, { 0.0f, 1.0f },       { kHalfPower, kHalfPower },
                                              { 0.0f, 0.0f }, { kHalfPower, 0.0f }, { 0.0f, kHalfPower } };
    static constexpr uint32_t kSurroundCount = 6;

    switch (ChannelCount)
    {
    case 1:
        return kMono;
    case 2:
        return kStereo;
    case kSurroundCount:
        return kSurround;
    default:
        return nullptr; // the game has no other files
    }
}

void AkMixInto(float* Output, const float* Input, uint32_t ChannelCount, uint32_t FrameCount, float Gain, float GainStep)
{
    const SidePair* Sides = GetSides(ChannelCount);

    if (Sides == nullptr)
    {
        return;
    }

    for (uint32_t Channel = 0; Channel < ChannelCount; ++Channel)
    {
        const SidePair Side = Sides[Channel];

        for (uint32_t Frame = 0; Frame < FrameCount && Side.m_Left + Side.m_Right != 0.0f; ++Frame)
        {
            const float Sample = Input[size_t{ Frame } * ChannelCount + Channel];
            const float FrameGain = Gain + GainStep * static_cast<float>(Frame);

            Output[size_t{ Frame } * kAkOutputChannels] += Sample * (FrameGain * Side.m_Left);
            Output[size_t{ Frame } * kAkOutputChannels + 1] += Sample * (FrameGain * Side.m_Right);
        }
    }
}
