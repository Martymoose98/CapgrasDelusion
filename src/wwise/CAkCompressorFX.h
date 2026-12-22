#pragma once

#include <vector>

#include "wwise/CAkEffect.h"

/**
 * @brief Turns down what is louder than a threshold, by how loud it has been in the last few milliseconds. After Wwise's class of that
 * name (0x140A6F800, read).
 *
 * The settings, 22 bytes: `f32` threshold in decibels, `f32` ratio, `f32` attack and `f32` release in seconds, `f32` volume in decibels,
 * `u8` the channel for the deepest tones too, `u8` all channels together (0x140A70420, read).
 */
class CAkCompressorFX final : public CAkEffect
{
public:
    enum Param : uint16_t
    {
        Param_Threshold = 0,
        Param_Ratio = 1,
        Param_Attack = 2,
        Param_Release = 3,
        Param_OutputLevel = 4,
        Param_ProcessLfe = 5,
        Param_IsLinked = 6,
    };

    bool SetParamsBlock(std::span<const uint8_t> Bytes) override;

    /** @brief 0x140A702A0 (read). */
    void SetParam(uint16_t ParamId, float Value) override;

    /** @brief 0x140A6F930 (read). The last two settings are only looked at here. */
    void Init(uint32_t ChannelCount, uint32_t SampleRate) override;

    /** @brief 0x140A6F840 (read). */
    bool Execute(std::span<float* const> Channels, uint32_t FrameCount, bool HasInput) override;

private:
    /** @brief What it remembers of the channels that it turns down together. */
    struct State
    {
        float m_ReductionDb = 0.0f;
        float m_MeanSquare = 0.0f;
    };

    /** @brief How far a value still is from its aim after one frame, as a factor. */
    float GetSmoothing(float Seconds) const noexcept;

    /** @brief 0x140A6FD60 for linked channels, 0x140A6FA90 for a single one (read). */
    void Process(State& Past, std::span<float* const> Channels, uint32_t FrameCount) const noexcept;

    float m_ThresholdDb = 0.0f;
    float m_Ratio = 1.0f;
    float m_Attack = 0.0f;
    float m_Release = 0.0f;
    float m_OutputGain = 1.0f;
    float m_LastOutputGain = 1.0f;
    bool m_bProcessLfe = true;
    bool m_bIsLinked = true;

    float m_SampleRate = 0.0f;
    uint32_t m_ChangedChannels = 0;
    uint32_t m_GroupSize = 1;
    std::vector<State> m_Groups;
};
