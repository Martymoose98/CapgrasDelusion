#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "wwise/AkERPatterns.h"
#include "wwise/AkFXTailHandler.h"
#include "wwise/AkReverbDsp.h"
#include "wwise/CAkEffect.h"

/**
 * @brief RoomVerb: a room's first echoes, one by one, and then its reverb. After Wwise's class of that name (vtable 0x140D397C0, read).
 *
 * The channels are added up into one. Its way to the echoes is a table of times and strengths for each ear. Its way to the reverb is a
 * delay, four filters that smear it out, and a row of units, each of them four delay lines that feed each other. Even units sound on the
 * left, odd ones on the right.
 *
 * Not built, for no setting of the game has them: the three filters for the tone.
 */
class CAkRoomVerbFX final : public CAkEffect
{
public:
    /** @brief The numbers that a value of the game changes a setting by, as far as they are built (0x140A52480, read). */
    enum ParamId : uint16_t
    {
        ParamId_DecayTime = 10,
        ParamId_HighFrequencyRatio = 11,
        ParamId_Diffusion = 15,
        ParamId_StereoWidth = 16,
        ParamId_FrontLevel = 50,
        ParamId_RearLevel = 51,
        ParamId_CenterLevel = 52,
        ParamId_LfeLevel = 53,
        ParamId_DryLevel = 60,
        ParamId_ReflectionsLevel = 61,
        ParamId_ReverbLevel = 62,
    };

    /** @param Patterns the rooms; it has to outlive the effect. Without the one that the settings name there are no early reflections. */
    explicit CAkRoomVerbFX(const AkERPatternMgr& Patterns) noexcept : m_Patterns(Patterns) {}

    bool SetParamsBlock(std::span<const uint8_t> Bytes) override;
    void SetParam(uint16_t ParamId, float Value) override;
    void Init(uint32_t ChannelCount, uint32_t SampleRate) override;
    bool Execute(std::span<float* const> Channels, uint32_t FrameCount, bool HasInput) override;

private:
    static constexpr uint32_t kChunkLength = 256;
    static constexpr uint32_t kDiffuserCount = 4;
    static constexpr uint32_t kUnitLineCount = 4;
    static constexpr uint32_t kSideCount = 2;
    static constexpr uint32_t kMaxPairCount = 3;

    using Chunk = std::array<float, kChunkLength>;
    using StereoChunk = std::array<Chunk, kSideCount>;

    /** @brief As factors, except the width. What changes here is reached over the first 256 frames of a block. */
    struct Levels
    {
        float m_StereoWidth = 0.0f; // degrees
        float m_Front = 0.0f;
        float m_Rear = 0.0f;
        float m_Center = 0.0f;
        float m_Lfe = 0.0f;
        float m_Dry = 0.0f;
        float m_Reflections = 0.0f;
        float m_Reverb = 0.0f;
    };

    /** @brief 0x140A52C40 (read), in the order of the bank. Times are in milliseconds unless it says otherwise. */
    struct Params
    {
        float m_DecayTime = 0.0f;          // seconds until 60 dB are gone, at low frequencies
        float m_HighFrequencyRatio = 0.0f; // that time divided by the one at the highest frequency
        float m_Diffusion = 0.0f;          // percent
        Levels m_Levels;
        bool m_bHasReflections = false;
        uint32_t m_Pattern = 0;
        float m_ReverbDelay = 0.0f;
        float m_RoomSize = 0.0f; // 100 doubles the pattern's times, -100 halves them
        float m_FrontRearDelay = 0.0f;
        float m_Density = 0.0f;   // percent of the way from the shortest to the longest lines
        float m_RoomShape = 0.0f; // the same for how much the lines differ
        uint32_t m_UnitCount = 0;
        bool m_bHasToneControls = false;
        float m_InputCenterGain = 0.0f;
        float m_InputLfeGain = 0.0f;

        // What Wwise's designer calls the tunings; the game leaves them alone.
        float m_LineTimeMin = 0.0f;
        float m_LineTimeMax = 0.0f;
        float m_LineTimeSpread = 0.0f; // percent
        float m_ShapeMin = 0.0f;
        float m_ShapeMax = 0.0f;
        float m_DiffuserTimeRatio = 0.0f; // percent of the next longer one
        float m_DiffuserTimeMax = 0.0f;
        float m_DiffuserTimeSpread = 0.0f; // percent
        float m_SteadyStateFrequency = 0.0f; // hertz
        float m_UnitDelay = 0.0f;            // of all units together
        float m_UnitDelaySpread = 0.0f;      // percent
    };

    /** @brief The room's first echoes. After DSP::ERUnitDual: 0x140A52F20 and 0x140A53220 (read). */
    class Reflections
    {
    public:
        void Setup(const AkERPattern& Pattern, float Scale, uint32_t SampleRate);
        void Process(std::span<const float> Input, StereoChunk& Output);

    private:
        struct Tap
        {
            uint32_t m_Delay;
            float m_Gain;
        };

        std::array<std::vector<Tap>, kSideCount> m_Taps;
        std::vector<float> m_History;
        size_t m_Position = 0;
    };

    /** @brief Lets all frequencies through, each a different time later. After DSP::AllpassFilter, 0x140A53760 (read). */
    struct Diffuser
    {
        AkReverbDelay m_Input;
        AkReverbDelay m_Output;
        float m_Gain = 0.0f;

        void Process(std::span<float> Samples) noexcept;
    };

    /** @brief Four lines that feed each other. After DSP::FDN4: 0x140A53FA0, 0x140A54B20 (read). */
    struct Unit
    {
        AkReverbDelay m_InputDelay;
        std::array<AkReverbDelay, kUnitLineCount> m_Lines;
        std::array<float, kUnitLineCount> m_Gains = {};
        std::array<float, kUnitLineCount> m_Feedbacks = {};
        std::array<float, kUnitLineCount> m_States = {};

        void SetDecay(float DecayTime, float HighFrequencyRatio, uint32_t SampleRate);
        void Process(std::span<const float> Input, std::span<Chunk* const> Outputs) noexcept;
    };

    /** @brief Keeps a steady level out. 0x140A53A50 (read). */
    struct SteadyStateFilter
    {
        float m_PastInput = 0.0f;
        float m_PastOutput = 0.0f;

        void Process(std::span<float> Samples, float Gain, float Feedback) noexcept;
    };

    /** @brief What a channel of the output is made of. */
    struct Speaker
    {
        enum class Side : uint8_t
        {
            Left,
            Right,
            Middle,
        };

        uint32_t m_Pair;
        Side m_Side;
        float Levels::*m_Level; // null: the reverb's alone
        bool m_bHasReflections;
        bool m_bIsRear;
    };

    void SetupUnits(void);
    void SetupDiffusers(void);
    void SetupReflections(void);
    void UpdateDecay(void);
    void UpdateDiffusion(void);
    void AddUp(std::span<float* const> Channels, uint32_t Start, std::span<float> Output) const;
    void ProcessChunk(std::span<float* const> Channels, uint32_t Start, uint32_t Count);
    void MixSpeaker(const Speaker& Target, std::span<float> Output) const;

    static std::span<const Speaker> GetSpeakers(uint32_t ChannelCount) noexcept;

    const AkERPatternMgr& m_Patterns;
    Params m_Params;
    Levels m_Levels; // where the last block ended
    bool m_bIsDecayDirty = false;
    bool m_bIsDiffusionDirty = false;

    std::span<const Speaker> m_Speakers;
    uint32_t m_PairCount = 0;
    uint32_t m_SampleRate = 0;
    uint32_t m_TailLength = 0;

    AkReverbDelay m_ReflectionsDelay;
    Reflections m_Reflections;
    std::array<AkReverbDelay, kSideCount> m_RearDelays;
    AkReverbDelay m_ReverbDelay;
    std::array<Diffuser, kDiffuserCount> m_Diffusers;
    std::vector<Unit> m_Units;
    std::array<SteadyStateFilter, kMaxPairCount * kSideCount> m_SteadyStateFilters;
    float m_SteadyStateFeedback = 0.0f;
    float m_UnitGain = 0.0f;

    // Of the 256 frames at work.
    StereoChunk m_FrontReflections = {};
    StereoChunk m_RearReflections = {};
    std::array<StereoChunk, kMaxPairCount> m_Pairs = {};

    AkFXTailHandler m_Tail;
};
