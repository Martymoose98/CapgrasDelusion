#pragma once

#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>
#include <vector>

#include "wwise/AkTypes.h"
#include "wwise/CAkResampler.h"

/**
 * @brief Knows where in their sources the sounds are whose events were posted with AkCallback_EnableGetSourcePlayPosition. The engine tells
 * it with each step, and the game asks from its own thread. After Wwise's class of that name, at 0x145227DF8.
 */
class CAkPositionRepository
{
public:
    using Clock = std::chrono::steady_clock;

    /** @brief 0x1409C7090 (read). @param Sound its number in the engine; an event can have several */
    void UpdatePositionInfo(AkPlayingId Id, uint64_t Sound, const AkSourcePosition& Position, Clock::time_point When);

    void RemoveSource(uint64_t Sound);

    /**
     * @brief Milliseconds from the beginning of the source, of the first sound that the event has started; nothing before that begins and
     * after its end. 0x1409C6A80 (read).
     * @param IsExtrapolated what has passed since the engine's last step counts as well, up to the source's end
     */
    std::optional<int32_t> GetSourcePlayPosition(AkPlayingId Id, bool IsExtrapolated, Clock::time_point Now) const;

private:
    /** @brief 40 bytes in retail. */
    struct Entry
    {
        AkPlayingId m_PlayingId;
        uint64_t m_Sound;
        Clock::time_point m_When;
        AkSourcePosition m_Position;
    };

    mutable std::mutex m_Mutex;
    std::vector<Entry> m_Entries;
};
