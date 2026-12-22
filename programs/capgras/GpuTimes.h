#pragma once

#include "libtp/rhi/EventTimer.h"

/**
 * @brief Writes what the timer has measured as a table with commas: a line for the frame, one for the CPU's replay of its commands, and one
 * per named range, each with its depth, its calls in a frame, and the median and the 95th percentile of the frames in milliseconds. Ours.
 */
bool WriteGpuTimes(const tp::rhi::EventTimer& Timer, const char* Path);
