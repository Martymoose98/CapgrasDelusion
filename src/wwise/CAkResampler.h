#pragma once

#include <cstdint>
#include <vector>

/** @brief Where a sound was in its source when a step of the engine began. The four numbers that 0x140A20B30 (read) hands on. */
struct AkSourcePosition
{
    uint32_t m_Frame = 0;
    float m_Rate = 1.0f;       // how fast it goes on from there; 1 is its own speed
    uint32_t m_FrameCount = 0; // of the whole source
    uint32_t m_SampleRate = 0; // 0: not known
};

/** @brief Where a playing sound's samples come from: frames of one float per channel at the source's own rate. */
class CAkVPLSrc
{
public:
    virtual ~CAkVPLSrc(void) = default;

    /** @brief A sound that is not ready waits without a break in anything else. */
    virtual bool IsReady(void) const = 0;

    /** @brief Asked for only when it is ready; 0 when there is nothing to play. */
    virtual uint32_t GetChannelCount(void) = 0;
    virtual uint32_t GetSampleRate(void) = 0;

    /** @brief The next frames, channels woven together; fewer than asked for only at the end. */
    virtual uint32_t Read(float* Output, uint32_t FrameCount) = 0;

    /** @brief True when Read has nothing more to give. */
    virtual bool IsOver(void) const = 0;

    /** @brief Plays again from its start, if it can. */
    virtual void Restart(void) {}

    /** @brief Goes on from there, if it can. */
    virtual void Seek(uint32_t /*Milliseconds*/) {}

    /** @brief How long it is with all its repetitions, in milliseconds; 0 when it has no end, or none that is known. */
    virtual float GetDuration(void) { return 0.0f; }

    /** @brief Where the next Read goes on. Not known for music, whose parts have a clock of their own. */
    virtual AkSourcePosition GetPosition(void) { return {}; }
};

/**
 * @brief Brings a source to the engine's rate and changes its pitch: straight lines between the source's samples, and steps of 1/65536.
 * After Wwise's class of that name (0x140A11EE0, 0x140A11B50, 0x140A1F0A0 and 0x140A1FC00, read).
 */
class CAkResampler
{
public:
    /**
     * @brief Fills Output with FrameCount frames; returns how many the source was good for.
     * @param PitchCents 1200 to the octave; a change of it is spread over 1024 frames
     */
    uint32_t Process(CAkVPLSrc& Source, float* Output, uint32_t FrameCount, float PitchCents);

    /** @brief True when the source is over and nothing of it is left here. */
    bool IsOver(const CAkVPLSrc& Source) const noexcept;

private:
    static constexpr uint32_t kFractionBits = 16;
    static constexpr uint32_t kOne = 1 << kFractionBits;
    static constexpr uint32_t kRampLength = 1024;

    void SetPitch(float PitchCents, float RateRatio);
    uint32_t GetStep(void) const noexcept;
    bool Fetch(CAkVPLSrc& Source);

    uint32_t m_ChannelCount = 0;
    float m_PitchCents = 0.0f;
    uint32_t m_StartStep = 0; // 0: nothing has been played yet
    uint32_t m_TargetStep = 0;
    uint32_t m_RampPosition = kRampLength;
    uint32_t m_Position = 0;    // from the first frame of m_Input on, in 1/65536
    std::vector<float> m_Input; // what has been read and is still needed
};
