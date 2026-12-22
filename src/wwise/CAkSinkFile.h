#pragma once

#include <chrono>
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

/**
 * @brief Writes what would be heard into a WAV file, as fast as a device would take it, and leaves the speakers alone. For tests; ours. The
 * file is whole after every tick, so that a program which is ended early leaves one that can be played.
 */
class CAkSinkFile
{
public:
    /** @brief False with a line in the log when the file cannot be written. */
    bool Start(const std::string& Path);

    /** @brief True when the next tick is due; false when it is not yet at the end of that time. */
    bool WaitForRoom(uint32_t Milliseconds) const;

    /** @brief kAkFramesPerTick frames of two channels. */
    void Submit(const std::vector<float>& Samples);

private:
    void WriteHeader(void);

    std::ofstream m_File;
    std::chrono::steady_clock::time_point m_Start;
    uint64_t m_FrameCount = 0;
};
