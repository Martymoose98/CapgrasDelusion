#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "wwise/AkRecordReader.h"
#include "wwise/CAkSrcLpHpFilter.h"

/** @brief The filters that effects are made of, as 0x140A45970 numbers them. */
enum class AkFilterType : uint32_t
{
    LowShelf = 0,
    Peaking = 1,
    HighShelf = 2,
    LowPass = 3,
    HighPass = 4,
    BandPass = 5,
    Notch = 6,
};

/**
 * @brief The well-known filters of Robert Bristow-Johnson's "Audio EQ Cookbook"; the passes are Butterworth's. 0x140A45970 (read).
 * @param Frequency at most 0.45 of the sample rate is used
 * @param GainDb only for the shelves and the peak
 * @param Q only for the peak, the band pass and the notch
 */
AkBiquad AkCreateFilter(AkFilterType Type, float SampleRate, float Frequency, float GainDb, float Q) noexcept;

/**
 * @brief A filter with its memory for every channel.
 *
 * Retail computes two or four frames at once where fewer than four channels are left: a frame's output is then written with the input and
 * the output of before the group alone. That is the same filter, but it rounds differently: with a high pass filter at 50 Hz one channel
 * gets ten times the rounding noise, 56 dB below full scale (measured). Ours does the same, and is equal to retail's to the bit.
 */
class AkBiquadFilterMulti
{
public:
    void Init(uint32_t ChannelCount) { m_Channels.assign(ChannelCount, {}); }

    /** @brief With the factors for the frames ahead. 0x140A45540 and 0x140A73180 (read). */
    void SetCoefficients(const AkBiquad& Filter) noexcept;

    /** @brief At most as many channels as Init was told. 0x140A46040 and 0x140A728E0 (read). */
    void Process(std::span<float* const> Channels, uint32_t FrameCount) noexcept;

private:
    static constexpr uint32_t kMostFramesAhead = 4;

    struct Memory
    {
        float m_Input[2] = {};
        float m_Output[2] = {};
    };

    template <uint32_t kFrames>
    void ProcessChannel(Memory& Past, float* Samples, uint32_t FrameCount) const noexcept;

    // What a frame of the group takes of an input within the group, by the distance; and of the last two inputs and outputs before it.
    float m_Ahead[kMostFramesAhead] = { 1.0f };
    float m_Input1[kMostFramesAhead] = {};
    float m_Input2[kMostFramesAhead] = {};
    float m_Output1[kMostFramesAhead] = {};
    float m_Output2[kMostFramesAhead] = {};
    std::vector<Memory> m_Channels;
};

/** @brief One of the filters a player of knobs can set: the equaliser has three of them, the guitar distortion six. */
class AkEqBand
{
public:
    /** @brief The settings of a band have the same order everywhere. */
    enum Param : uint32_t
    {
        Param_FilterType = 0,
        Param_Gain = 1,
        Param_Frequency = 2,
        Param_Q = 3,
        Param_IsOn = 4,
        kParamCount = 5,
    };

    /** @brief 17 bytes. */
    void ReadSettings(AkRecordReader& Record) noexcept;

    /** @brief False for a number that a band does not have. */
    bool SetParam(uint32_t ParamId, float Value, float GainLimitDb) noexcept;

    void Init(uint32_t ChannelCount) { m_Filter.Init(ChannelCount); }

    /** @brief As the settings number it; the effects do not agree on that. */
    uint32_t GetFilterType(void) const noexcept { return m_FilterType; }

    /** @brief A band that is off keeps its memory as it is. */
    void Process(AkFilterType Type, float SampleRate, std::span<float* const> Channels, uint32_t FrameCount) noexcept;

private:
    uint32_t m_FilterType = 0;
    float m_GainDb = 0.0f;
    float m_Frequency = 1000.0f;
    float m_Q = 1.0f;
    bool m_bIsOn = false;
    bool m_bIsChanged = true;
    AkBiquadFilterMulti m_Filter;
};
