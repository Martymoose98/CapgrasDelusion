#pragma once

#include <cstdint>
#include <span>

/**
 * @brief A value that moves evenly over a block and never quite reaches its end, which is the next block's start. Retail works on four
 * frames at once and adds four steps to each; ours does the same one by one, so that the rounding is the same.
 */
class AkRamp
{
public:
    AkRamp(float From, float To, uint32_t FrameCount) noexcept
    {
        const float Step = (To - From) / static_cast<float>(FrameCount);
        float Value = From;

        for (float& Lane : m_Lanes)
        {
            Lane = Value;
            Value += Step;
        }

        m_GroupStep = Step * static_cast<float>(kLaneCount);
    }

    float Next(void) noexcept
    {
        float& Lane = m_Lanes[m_Index];
        const float Value = Lane;

        Lane += m_GroupStep;
        m_Index = (m_Index + 1) % kLaneCount;

        return Value;
    }

private:
    static constexpr uint32_t kLaneCount = 4;

    float m_Lanes[kLaneCount] = {};
    float m_GroupStep = 0.0f;
    uint32_t m_Index = 0;
};

/** @brief A volume that goes from one factor to another within the block, for all channels. 0x140A45310 (read). */
void AkApplyGain(std::span<float* const> Channels, uint32_t FrameCount, float From, float To) noexcept;

/** @brief A volume as the settings of effects have it, in decibels, as a factor. Inlined, as in 0x140A48B20 (read). */
float AkGetOutputGain(float Decibels) noexcept;

/**
 * @brief How many of the channels an effect changes that leaves out the one for the deepest tones. Retail asks the speakers' mask; an
 * effect here only knows how many channels there are, so that six and eight stand for 5.1 and 7.1, where it is the last (inferred).
 */
constexpr uint32_t AkGetChannelsWithoutLfe(uint32_t ChannelCount) noexcept
{
    constexpr uint32_t kChannels5Point1 = 6;
    constexpr uint32_t kChannels7Point1 = 8;

    return ChannelCount == kChannels5Point1 || ChannelCount == kChannels7Point1 ? ChannelCount - 1 : ChannelCount;
}
