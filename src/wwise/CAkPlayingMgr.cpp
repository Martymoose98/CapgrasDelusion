#include "wwise/CAkPlayingMgr.h"

void CAkPlayingMgr::AddPlayingId(AkPlayingId Id, const Entry& Values)
{
    const std::lock_guard Lock(m_Mutex);
    m_Entries.insert_or_assign(Id, Values);
}

void CAkPlayingMgr::AddAction(AkPlayingId Id)
{
    const std::lock_guard Lock(m_Mutex);
    const auto Found = m_Entries.find(Id);

    if (Found != m_Entries.end())
    {
        ++Found->second.m_ActionCount;
    }
}

void CAkPlayingMgr::AddSound(AkPlayingId Id)
{
    const std::lock_guard Lock(m_Mutex);
    const auto Found = m_Entries.find(Id);

    if (Found != m_Entries.end())
    {
        ++Found->second.m_SoundCount;
    }
}

void CAkPlayingMgr::SetDuration(AkPlayingId Id, float Milliseconds)
{
    const std::lock_guard Lock(m_Mutex);
    const auto Found = m_Entries.find(Id);

    if (Found != m_Entries.end() && Found->second.m_Duration == 0.0f)
    {
        Found->second.m_Duration = Milliseconds;
    }
}

void CAkPlayingMgr::RemoveAction(AkPlayingId Id)
{
    Remove(Id, &Entry::m_ActionCount);
}

void CAkPlayingMgr::RemoveSound(AkPlayingId Id)
{
    Remove(Id, &Entry::m_SoundCount);
}

/** @brief 0x1409B5B30 (read): the number is gone before the caller is told, and the lock is open meanwhile. */
void CAkPlayingMgr::Remove(AkPlayingId Id, uint32_t Entry::* Count)
{
    Entry Ended;

    {
        const std::lock_guard Lock(m_Mutex);
        const auto Found = m_Entries.find(Id);

        if (Found == m_Entries.end())
        {
            return;
        }

        Entry& Values = Found->second;
        Values.*Count -= Values.*Count != 0 ? 1 : 0;

        if (Values.m_SoundCount != 0 || Values.m_ActionCount != 0)
        {
            return;
        }

        Ended = Values;
        m_Entries.erase(Found);
    }

    if ((Ended.m_Flags & AkCallback_EndOfEvent) != 0 && Ended.m_pCallback != nullptr)
    {
        Ended.m_pCallback(AkCallback_EndOfEvent, { Ended.m_pCookie, Ended.m_ObjectId, Id, Ended.m_EventId });
    }
}

std::optional<CAkPlayingMgr::Entry> CAkPlayingMgr::Find(AkPlayingId Id) const
{
    const std::lock_guard Lock(m_Mutex);
    const auto Found = m_Entries.find(Id);

    return Found != m_Entries.end() ? std::optional(Found->second) : std::nullopt;
}

size_t CAkPlayingMgr::GetCount(void) const
{
    const std::lock_guard Lock(m_Mutex);

    return m_Entries.size();
}
