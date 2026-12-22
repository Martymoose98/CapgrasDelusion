#pragma once

#include "wwise/AkEqBand.h"
#include "wwise/CAkEffect.h"

/**
 * @brief An equaliser of three filters, one after the other, and a volume. After Wwise's class of that name (0x140A45FC0, read).
 *
 * The settings, 56 bytes: three bands of `u32` filter, `f32` gain in decibels, `f32` frequency, `f32` Q, `u8` on; then `f32` volume in
 * decibels and `u8` the channel for the deepest tones too (0x140A46E50, read). The filters are numbered low pass, high pass, band pass,
 * notch, low shelf, high shelf, peak (0x140A45540, read).
 */
class CAkParameterEQFX final : public CAkEffect
{
public:
    /** @brief Those of the bands come first, five for each in the order of AkEqBand::Param. */
    enum Param : uint16_t
    {
        Param_OutputLevel = 15,
        Param_ProcessLfe = 16,
    };

    bool SetParamsBlock(std::span<const uint8_t> Bytes) override;

    /** @brief 0x140A46CE0 (read). */
    void SetParam(uint16_t ParamId, float Value) override;

    /** @brief 0x140A46900 (read). */
    void Init(uint32_t ChannelCount, uint32_t SampleRate) override;

    /** @brief 0x140A46040 (read). */
    bool Execute(std::span<float* const> Channels, uint32_t FrameCount, bool HasInput) override;

private:
    static constexpr uint32_t kBandCount = 3;

    AkEqBand m_Bands[kBandCount];
    float m_OutputLevelDb = 0.0f;
    float m_LastOutputGain = 1.0f;
    float m_SampleRate = 0.0f;
    bool m_bProcessLfe = true;
};
