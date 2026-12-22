#pragma once

#include <mutex>
#include <optional>
#include <unordered_map>

#include "wwise/AkTypes.h"

/** @brief What a caller of PostEvent wants to hear about; the numbers are Wwise's. */
enum AkCallbackType : uint32_t
{
    AkCallback_EndOfEvent = 1 << 0,

    /** @brief No call: GetSourcePlayPosition knows its sounds. */
    AkCallback_EnableGetSourcePlayPosition = 1 << 20,
};

struct AkEventCallbackInfo
{
    void* m_pCookie;
    AkGameObjectId m_ObjectId;
    AkPlayingId m_PlayingId;
    uint32_t m_EventId;
};

/** @brief Called on the engine's thread, which waits for it. */
using AkCallbackFunc = void (*)(AkCallbackType Type, const AkEventCallbackInfo& Info);

/**
 * @brief Knows what became of every event that was posted: how many of its actions wait and how many of its sounds are there. When there is
 * nothing left the caller is told, and the number is forgotten. After Wwise's class of that name, at 0x145227E30.
 */
class CAkPlayingMgr
{
public:
    struct Entry
    {
        uint32_t m_SoundCount = 0;  // +0x20
        uint32_t m_ActionCount = 1; // +0x24: the event itself, until it is carried out
        uint32_t m_EventId = 0;     // +0x28
        AkGameObjectId m_ObjectId = kAkInvalidGameObject;
        AkCallbackFunc m_pCallback = nullptr;
        void* m_pCookie = nullptr;
        uint32_t m_Flags = 0; // +0x60

        /** @brief Milliseconds of its first sound; 0 before that begins, and for one without an end. As the callback AK_Duration tells. */
        float m_Duration = 0.0f;
    };

    /** @brief 0x1409B5690 (read). */
    void AddPlayingId(AkPlayingId Id, const Entry& Values);

    void AddAction(AkPlayingId Id);    // 0x1409B5610 (inferred from its callers)
    void RemoveAction(AkPlayingId Id); // 0x1409B6CF0 (read)
    void AddSound(AkPlayingId Id);

    /** @brief A sound of it has begun, whose length is known from now on; that of the first one counts. */
    void SetDuration(AkPlayingId Id, float Milliseconds);
    void RemoveSound(AkPlayingId Id);

    /** @brief Empty when it is over. */
    std::optional<Entry> Find(AkPlayingId Id) const;
    size_t GetCount(void) const;

private:
    void Remove(AkPlayingId Id, uint32_t Entry::* Count);

    mutable std::mutex m_Mutex;
    std::unordered_map<AkPlayingId, Entry> m_Entries;
};
