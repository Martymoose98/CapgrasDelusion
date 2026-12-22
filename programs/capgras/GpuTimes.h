#pragma once

#include <vector>

#include "libtp/rhi/EventTimer.h"

/**
 * @brief Writes what the timer has measured as a table with commas: a line for the frame, one for the CPU's replay of its commands, one for
 * the head start that the replay had, one for the waits that are taken out, one for the frame with nothing taken out and no head start, and
 * one per named range. Each has its depth, its calls in a frame, and the median and the 95th
 * percentile of the frames in milliseconds. Ours.
 */
bool WriteGpuTimes(const tp::rhi::EventTimer& Timer, const std::vector<double>& UsualFrameTimes, const char* Path);
