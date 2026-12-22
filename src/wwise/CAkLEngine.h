#pragma once

#include <cstdint>

#include "wwise/AkTypes.h"

/**
 * @brief Adds FrameCount frames of ChannelCount channels to a stretch of the output, two channels. One channel goes to both sides at -3 dB;
 * of six the middle one too, and the rear ones each to its side (0x1409A3AB0, read, with its table at 0x140D28750).
 * @param GainStep is added to the gain with every frame
 */
void AkMixInto(float* Output, const float* Input, uint32_t ChannelCount, uint32_t FrameCount, float Gain, float GainStep);
