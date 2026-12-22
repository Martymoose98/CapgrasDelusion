#pragma once

#include <vector>

#include "wwise/AkFXTailHandler.h"
#include "wwise/CAkEffect.h"

/**
 * @brief Keeps peaks below a threshold: the sound is delayed a little, so that it can be turned down before a peak arrives. After Wwise's
 * class of that name (0x140A46F20, read).
 *
 * The settings, 22 bytes: `f32` threshold in decibels, `f32` ratio, `f32` look-ahead and `f32` release in seconds, `f32` volume in
 * decibels, `u8` the channel for the deepest tones too, `u8` all channels together (0x140A48B20, read).
 */
class CAkPeakLimiterFX final : public CAkEffect
{
public:
    enum Param : uint16_t
    {
        Param_Threshold = 0,
        Param_Ratio = 1,
        Param_LookAhead = 2,
        Param_Release = 3,
        Param_OutputLevel = 4,
        Param_ProcessLfe = 5,
        Param_IsLinked = 6,
    };

    bool SetParamsBlock(std::span<const uint8_t> Bytes) override;

    /** @brief 0x140A489E0 (read). */
    void SetParam(uint16_t ParamId, float Value) override;

    /** @brief 0x140A47120 (read). */
    void Init(uint32_t ChannelCount, uint32_t SampleRate) override;

    /** @brief 0x140A46F80 (read). */
    bool Execute(std::span<float* const> Channels, uint32_t FrameCount, bool HasInput) override;

private:
    /** @brief What it remembers of the channels that it turns down together. */
    struct State
    {
        float m_ReductionDb = 0.0f;
        float m_Peak = 0.0f;
        float m_NextPeak = 0.0f; // the largest since the peak
        uint32_t m_HoldFrames = 0;
    };

    /** @brief Forgets everything. 0x140A47150 and 0x140A487F0 (read). */
    void SetUp(void);

    /** @brief Looks for the peak in what the first block brings before anything of it is heard. */
    void FindFirstPeak(State& Past, std::span<float* const> Channels, uint32_t FrameCount) const noexcept;

    /** @brief 0x140A47920 for linked channels, 0x140A472C0 for a single one (read). */
    void Process(State& Past, std::span<float* const> Channels, std::span<std::vector<float>> Lines, uint32_t FrameCount) const noexcept;

    float GetExcessDb(float Peak) const noexcept;

    float m_ThresholdDb = 0.0f;
    float m_Ratio = 1.0f;
    float m_LookAhead = 0.0f;
    float m_Release = 0.0f;
    float m_OutputGain = 1.0f;
    float m_LastOutputGain = 1.0f;
    bool m_bProcessLfe = true;
    bool m_bIsLinked = true;
    bool m_bHasNewDelay = true;

    uint32_t m_ChannelCount = 0;
    float m_SampleRate = 0.0f;
    uint32_t m_LookAheadFrames = 0;
    uint32_t m_Offset = 0;
    uint32_t m_GroupSize = 1;
    bool m_bIsFirst = true;
    std::vector<std::vector<float>> m_Lines; // one for each channel
    std::vector<State> m_Groups;
    AkFXTailHandler m_Tail;
};
