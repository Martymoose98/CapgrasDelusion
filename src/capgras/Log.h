#pragma once

#include <cstdint>

namespace capgras
{

/** @brief printf to stdout and to an attached debugger, one line per call. Ours. */
void Log(const char* Pattern, ...);

/**
 * @brief Says once per address that the program reached something of retail's that is not built yet. Ours: it keeps the gaps
 * visible, so a run lists what to build next.
 */
void NotBuilt(uint64_t RetailAddress, const char* What);

} // namespace capgras
