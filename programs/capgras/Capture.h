#pragma once

#include "libtp/rhi/Device.h"

/** @brief Writes the back buffer to a 24-bit BMP. The queue must be idle and the frame not shown yet. Ours, for the checks. */
bool CaptureBackBuffer(tp::rhi::Device& Device, tp::rhi::Swapchain& Swapchain, const char* Path);
