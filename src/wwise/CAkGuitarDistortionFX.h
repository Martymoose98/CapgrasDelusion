#pragma once

#include <vector>

#include "wwise/AkEqBand.h"
#include "wwise/CAkEffect.h"

/**
 * @brief Three filters, a valve that is driven too far, and three more filters. After Wwise's class of that name (0x140A716B0, read).
 *
 * The settings, 126 bytes: six bands of `u32` filter, `f32` gain in decibels, `f32` frequency, `f32` Q, `u8` on; `u32` kind of distortion;
 * `f32` drive, `f32` tone and `f32` rectification in percent; `f32` volume in decibels; `f32` share of the distorted sound in percent
 * (0x140A72580, read). The filters are numbered as in AkFilterType.
 */
class CAkGuitarDistortionFX final : public CAkEffect
{
public:
    enum class Distortion : uint32_t
    {
        None = 0,
        Overdrive = 1,
        Heavy = 2,
        Fuzz = 3,
        Clip = 4,
    };

    /** @brief The bands before the distortion are 0 to 24, those behind it 30 to 54: ten for each, in the order of AkEqBand::Param. */
    enum Param : uint16_t
    {
        Param_FirstBandBehind = 30,
        Param_Distortion = 60,
        Param_Drive = 61,
        Param_Tone = 62,
        Param_Rectification = 63,
        Param_OutputLevel = 64,
        Param_WetDryMix = 65,
    };

    bool SetParamsBlock(std::span<const uint8_t> Bytes) override;

    /** @brief 0x140A72190 (read). */
    void SetParam(uint16_t ParamId, float Value) override;

    /** @brief 0x140A71B70 (read). */
    void Init(uint32_t ChannelCount, uint32_t SampleRate) override;

    /** @brief 0x140A71850 (read). */
    bool Execute(std::span<float* const> Channels, uint32_t FrameCount, bool HasInput) override;

private:
    static constexpr uint32_t kBandsBefore = 3;
    static constexpr uint32_t kBandCount = 6;

    /** @brief What moves evenly from one block to the next. */
    struct Levels
    {
        float m_Drive = 0.0f;
        float m_InputGain = 1.0f;
        float m_WetGain = 1.0f;
        float m_DryGain = 0.0f;
    };

    /** @brief Takes away what the lopsided valve adds at 0 Hz: a high pass filter of one pole at 40 Hz. 0x140A53960 (read). */
    struct DcFilter
    {
        float m_Input = 0.0f;
        float m_Output = 0.0f;
    };

    Levels GetLevels(void) const noexcept;
    void ProcessBands(uint32_t First, uint32_t Last, std::span<float* const> Channels, uint32_t FrameCount) noexcept;

    /** @brief 0x140A739B0 (read). */
    void ProcessFuzz(const Levels& Now, float* Samples, uint32_t FrameCount) const noexcept;

    void RemoveDc(DcFilter& Past, float* Samples, uint32_t FrameCount) const noexcept;

    /** @brief Says what is set but not built yet. */
    void CheckSettings(void) const;

    AkEqBand m_Bands[kBandCount];
    Distortion m_Distortion = Distortion::None;
    float m_Drive = 0.0f;
    float m_Tone = 0.0f;
    float m_Rectification = 0.0f;
    float m_OutputGain = 1.0f;
    float m_WetDryMix = 100.0f;

    float m_SampleRate = 0.0f;
    Levels m_LastLevels;
    std::vector<DcFilter> m_DcFilters;
    std::vector<float> m_Dry;
};
