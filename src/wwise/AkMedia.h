#pragma once

#include <atomic>
#include <cstdint>
#include <memory>

/** @brief What a sound's samples are like. Frames of one float per channel. */
struct AkMediaFormat
{
    uint32_t m_ChannelCount = 0;
    uint32_t m_SampleRate = 0;
    uint64_t m_FrameCount = 0;
    uint64_t m_LoopStart = 0; // where a loop goes back to
    uint64_t m_LoopEnd = 0;   // the first frame behind the loop
};

/** @brief Goes through a sound's samples once. Every playing sound has its own. */
class AkSampleReader
{
public:
    virtual ~AkSampleReader(void) = default;

    virtual const AkMediaFormat& GetFormat(void) const noexcept = 0;

    /** @brief The next frames, channels woven together; fewer than asked for only at the end. */
    virtual uint32_t Read(float* Output, uint32_t FrameCount) = 0;
    virtual void Seek(uint64_t Frame) = 0;
};

/** @brief Where samples come from: a file, or a small generator. It can be opened when IsReady says so. */
class AkMedia
{
public:
    virtual ~AkMedia(void) = default;

    bool IsReady(void) const noexcept { return m_bIsReady; }

    /** @brief Null when the file is missing, damaged or of an unknown kind. */
    virtual std::unique_ptr<AkSampleReader> Open(void) const = 0;

protected:
    void SetReady(void) noexcept { m_bIsReady = true; }

private:
    std::atomic<bool> m_bIsReady = false;
};
