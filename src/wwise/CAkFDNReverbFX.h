#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "wwise/AkFXTailHandler.h"
#include "wwise/CAkEffect.h"

/**
 * @brief The Matrix Reverb: delay lines whose ends are fed back into all of them, after Jot and Chaigne. After Wwise's class of that name
 * (vtable 0x140D4D000, read). All channels are added up, every line's end goes through a low pass filter, and each channel of the output
 * takes the ends with signs of its own.
 *
 * Built are twelve lines, which is what every setting of the game has; retail also knows 4, 8 and 16.
 */
class CAkFDNReverbFX final : public CAkEffect
{
public:
    static constexpr uint32_t kLineCount = 12;
    static constexpr uint32_t kMaxLineCount = 16;

    /** @brief The numbers that a value of the game changes a setting by (0x140A8C420, read). From 8 on: the lines' lengths. */
    enum ParamId : uint16_t
    {
        ParamId_DecayTime = 0,
        ParamId_HighFrequencyRatio = 1,
        ParamId_LineCount = 2,
        ParamId_DryLevel = 3,
        ParamId_WetLevel = 4,
        ParamId_PreDelay = 5,
        ParamId_ProcessLfe = 6,
        ParamId_LengthsMode = 7,
        ParamId_FirstLength = 8,
    };

    bool SetParamsBlock(std::span<const uint8_t> Bytes) override;
    void SetParam(uint16_t ParamId, float Value) override;
    void Init(uint32_t ChannelCount, uint32_t SampleRate) override;
    bool Execute(std::span<float* const> Channels, uint32_t FrameCount, bool HasInput) override;

    /** @brief In frames, the shortest first. */
    const std::array<uint32_t, kLineCount>& GetLineLengths(void) const noexcept { return m_LineLengths; }

private:
    /** @brief 0x140A8C580 and 0x140A8C3D0, whose values stand here (read). */
    struct Params
    {
        float m_DecayTime = 4.0f;          // seconds until 60 dB are gone, at low frequencies
        float m_HighFrequencyRatio = 2.0f; // that time divided by the one at the highest frequency
        float m_DryGain = 0.70794576f;     // -3 dB
        float m_WetGain = 0.31622776f;     // -10 dB
        uint32_t m_LineCount = 8;
        float m_PreDelay = 0.0f; // seconds
        bool m_bProcessLfe = true;
        uint32_t m_LengthsMode = 0; // 0: the plug-in's own lengths, 1: those below
        std::array<float, kMaxLineCount> m_Lengths = {}; // milliseconds
    };

    /** @brief A line that is written where it is read, so what comes out went in one length before. */
    struct DelayLine
    {
        std::vector<float> m_Samples;
        size_t m_Position = 0;

        void Reset(size_t Length);
        float Exchange(float Input) noexcept;
    };

    using Signs = std::array<float, kLineCount>;

    void Setup(void);
    void UpdateDecay(void);
    const Signs& GetSigns(uint32_t Channel) const noexcept;

    Params m_Params;
    bool m_bIsDirty = true; // a setting that needs other lines has changed; the reverb begins anew

    uint32_t m_ChannelCount = 0;
    uint32_t m_ProcessedCount = 0;
    uint32_t m_SampleRate = 0;

    std::array<uint32_t, kLineCount> m_LineLengths = {};
    std::array<DelayLine, kLineCount> m_Lines;
    DelayLine m_PreDelay;

    // What the decay's settings were when the factors below came out of them.
    float m_DecayTime = 0.0f;
    float m_HighFrequencyRatio = 0.0f;
    uint32_t m_TailLength = 0;
    std::array<float, kLineCount> m_LineGains = {};
    std::array<float, kLineCount> m_LineFeedbacks = {};
    float m_ToneGain = 0.0f;
    float m_TonePastGain = 0.0f;
    float m_SteadyStateFeedback = 0.0f;

    // Where the last block ended.
    std::array<float, kLineCount> m_LineStates = {};
    float m_TonePast = 0.0f;
    float m_SteadyStatePastInput = 0.0f;
    float m_SteadyStatePastOutput = 0.0f;
    float m_DryGain = 0.0f;
    float m_WetGain = 0.0f;

    AkFXTailHandler m_Tail;
};
