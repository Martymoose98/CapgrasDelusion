#pragma once

#include <cstdint>

using AkGameObjectId = uint64_t;
using AkPlayingId = uint32_t;

static constexpr AkGameObjectId kAkInvalidGameObject = ~AkGameObjectId{ 0 };
static constexpr AkPlayingId kAkInvalidPlayingId = 0;

static constexpr uint32_t kAkOutputChannels = 2;
static constexpr uint32_t kAkSampleRate = 48000; // 0x1409ADD80 (read)

/** @brief The engine's step: it reads events, moves fades on and mixes once for every 1024 frames (0x140974010, read). */
static constexpr uint32_t kAkFramesPerTick = 1024;
static constexpr uint32_t kAkMillisecondsPerSecond = 1000;

/** @brief Rounded down, as in retail (0x14152EF04, measured: 21). */
static constexpr uint32_t kAkMillisecondsPerTick = kAkFramesPerTick * kAkMillisecondsPerSecond / kAkSampleRate;

/** @brief To the nearest frame. As the music engine does it everywhere (0x140A3A660, read). */
constexpr int32_t AkMillisecondsToFrames(double Milliseconds) noexcept
{
    constexpr double kSecondsPerMillisecond = 0.001;
    const double Frames = kAkSampleRate * Milliseconds * kSecondsPerMillisecond;

    return static_cast<int32_t>(Frames <= 0.0 ? Frames - 0.5 : Frames + 0.5);
}

/** @brief 0x140A31510 (read). */
constexpr int32_t AkFramesToMilliseconds(int64_t Frames) noexcept
{
    const double Milliseconds = static_cast<double>(Frames) * kAkMillisecondsPerSecond / kAkSampleRate;

    return static_cast<int32_t>(Milliseconds <= 0.0 ? Milliseconds - 0.5 : Milliseconds + 0.5);
}

/** @brief Wwise's number for a name: FNV-1 with capital letters taken as small ones (0x1403CA110, read). */
uint32_t AkGetIdFromString(const char* Name) noexcept;

/** @brief 31 bits by chance, from the same generator as AkRandom. */
uint32_t AkRandomBits(void) noexcept;

/** @brief From 0 up to, but not reaching, 1. Retail's generator, whose state is at 0x145227E48 (0x1409DCB10, read). */
double AkRandom(void) noexcept;
