#include "wwise/CAkPositionRepository.h"

#include <algorithm>

void CAkPositionRepository::UpdatePositionInfo(AkPlayingId Id, uint64_t Sound, const AkSourcePosition& Position, Clock::time_point When)
{
    const std::lock_guard Lock(m_Mutex);
    const auto Found = std::find_if(m_Entries.begin(), m_Entries.end(), [Sound](const Entry& Known) { return Known.m_Sound == Sound; });

    if (Found != m_Entries.end())
    {
        Found->m_When = When;
        Found->m_Position = Position;
    }
    else
    {
        m_Entries.push_back({ Id, Sound, When, Position });
    }
}

void CAkPositionRepository::RemoveSource(uint64_t Sound)
{
    const std::lock_guard Lock(m_Mutex);
    std::erase_if(m_Entries, [Sound](const Entry& Known) { return Known.m_Sound == Sound; });
}

std::optional<int32_t> CAkPositionRepository::GetSourcePlayPosition(AkPlayingId Id, bool IsExtrapolated, Clock::time_point Now) const
{
    const std::lock_guard Lock(m_Mutex);
    const auto Found = std::find_if(m_Entries.begin(), m_Entries.end(), [Id](const Entry& Known) { return Known.m_PlayingId == Id; });

    if (Found == m_Entries.end() || Found->m_Position.m_SampleRate == 0)
    {
        return std::nullopt;
    }

    const AkSourcePosition& Position = Found->m_Position;
    const float PerFrame = 1.0f / static_cast<float>(Position.m_SampleRate);
    const auto ToMilliseconds = [PerFrame](uint32_t Frames)
    { return static_cast<float>(Frames) * static_cast<float>(kAkMillisecondsPerSecond) * PerFrame; };

    float Result = ToMilliseconds(Position.m_Frame);

    if (IsExtrapolated)
    {
        Result += std::chrono::duration<float, std::milli>(Now - Found->m_When).count() * Position.m_Rate;
    }

    return std::min(static_cast<int32_t>(Result), static_cast<int32_t>(ToMilliseconds(Position.m_FrameCount)));
}
