#pragma once

#include <vector>

#include "wwise/AkFXTailHandler.h"
#include "wwise/CAkEffect.h"

/**
 * @brief An echo that can feed itself. After Wwise's class of that name (0x140A42EA0, read), with its CAkDelayFXDSP and CAkDelayFXParams.
 *
 * The settings, 18 bytes: `f32` seconds, `f32` feedback and `f32` share of the echo in percent, `f32` volume in decibels, `u8` feedback is
 * on, `u8` the channel for the deepest tones too (0x140A43350, read).
 */
class CAkDelayFX final : public CAkEffect
{
public:
    enum Param : uint16_t
    {
        Param_DelayTime = 0,
        Param_Feedback = 1,
        Param_WetDryMix = 2,
        Param_OutputLevel = 3,
        Param_IsFeedbackOn = 4,
        Param_ProcessLfe = 5,
    };

    bool SetParamsBlock(std::span<const uint8_t> Bytes) override;

    /** @brief 0x140A431F0 (read). */
    void SetParam(uint16_t ParamId, float Value) override;

    void Init(uint32_t ChannelCount, uint32_t SampleRate) override;

    /** @brief 0x140A42F20 and 0x140A43590 (read). */
    bool Execute(std::span<float* const> Channels, uint32_t FrameCount, bool HasInput) override;

private:
    /** @brief What moves evenly from one block to the next. */
    struct Levels
    {
        float m_Feedback = 0.0f;
        float m_WetDryMix = 0.0f;
        float m_Output = 1.0f;
    };

    /** @brief Forgets the echo. 0x140A43480 (read). */
    void SetUpDelay(void);

    /** @brief Until the echoes are 60 dB down, but at most a hundred of them. 0x140A43410 (read). */
    uint32_t ComputeTailLength(void) const noexcept;

    Levels m_Levels;
    Levels m_LastLevels;
    float m_DelayTime = 0.0f;
    bool m_bIsFeedbackOn = true;
    bool m_bProcessLfe = true;
    bool m_bHasNewDelay = true;
    bool m_bHasNewTail = true; // a new delay alone does not count, in retail neither

    uint32_t m_ChannelCount = 0;
    uint32_t m_SampleRate = 0;
    uint32_t m_Offset = 0;
    uint32_t m_TailLength = 0;
    std::vector<std::vector<float>> m_Lines; // one for each channel
    AkFXTailHandler m_Tail;
};
