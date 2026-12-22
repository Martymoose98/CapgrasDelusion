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

/** @brief From 0 up to, but not reaching, 1. Retail's generator, whose state is at 0x145227E48 (0x1409DCB10, read). */
double AkRandom(void) noexcept;
