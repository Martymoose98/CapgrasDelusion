#pragma once

#include <cstdint>
#include <vector>

/** @brief The frequency that a setting from 0 to 100 stands for; more of it lets less through. 0x140A18620 (read). */
float AkGetLowPassFrequency(float Setting) noexcept;
float AkGetHighPassFrequency(float Setting) noexcept;

/** @brief Two poles, two zeros: y = b0 x + b1 x' + b2 x'' - a1 y' - a2 y''. */
struct AkBiquad
{
    float m_B0 = 1.0f;
    float m_B1 = 0.0f;
    float m_B2 = 0.0f;
    float m_A1 = 0.0f;
    float m_A2 = 0.0f;

    /** @brief Butterworth's, as steep as two poles are without a bump. 0x1409F7B10 and 0x1409F7690 (read). */
    static AkBiquad CreateLowPass(float Frequency) noexcept;
    static AkBiquad CreateHighPass(float Frequency) noexcept;
};

/**
 * @brief The low and the high pass filter of a playing sound. After Wwise's class of that name (0x1409F8300, read). A new setting is
 * reached in eight steps over one tick; below 0.1 a filter is off.
 */
class CAkSrcLpHpFilter
{
public:
    /** @brief One tick of ChannelCount channels, woven together, in place. */
    void Process(float* Samples, uint32_t ChannelCount, uint32_t FrameCount, float LowPass, float HighPass);

private:
    struct Memory
    {
        float m_Input[2] = {};
        float m_Output[2] = {};
    };

    struct Stage
    {
        float m_Setting = 0.0f;
        std::vector<Memory> m_Channels;
    };

    using CreateFunction = AkBiquad (*)(float Frequency) noexcept;
    using FrequencyFunction = float (*)(float Setting) noexcept;

    void ProcessStage(Stage& State, float* Samples, uint32_t ChannelCount, uint32_t FrameCount, float Setting, CreateFunction Create,
                      FrequencyFunction GetFrequency) const;

    Stage m_LowPass;
    Stage m_HighPass;
    bool m_bIsFirst = true;
};
