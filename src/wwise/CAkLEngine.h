#pragma once

#include <cstdint>

#include "wwise/AkTypes.h"
#include "wwise/AkVorbisDecoder.h"
#include "wwise/CAkTransition.h"

/**
 * @brief Adds FrameCount frames of a sound, from SourceStart on, to a stretch of the output. One channel goes to both sides at -3 dB,
 * as the engine's own mix from a middle speaker to two does.
 * @param GainStep is added to the gain with every frame
 */
void AkMixInto(float* Output, const AkPcm& Source, int64_t SourceStart, int64_t FrameCount, float Gain, float GainStep);
