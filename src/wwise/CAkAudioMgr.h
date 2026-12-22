#pragma once

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>

#include "wwise/AkVorbisDecoder.h"
#include "wwise/CAkBankMgr.h"
#include "wwise/CAkLEngine.h"
#include "wwise/CAkMusicNode.h"
#include "wwise/CAkSinkXAudio2.h"

/** @brief What the engine needs to know to start. */
struct AkInitSettings
{
    std::string m_SoundFolder; // with the packages, ending in a slash
    std::string m_ProgramPath; // the game's program, for the codebooks in it
    std::string m_Language;    // of the voices, as the packages name it
};

/**
 * @brief The sound engine's front: takes events and has them played. After Wwise's class of that name; what is behind it is our own
 * reading of the game's banks, as far as the title needs it: play actions on sounds and on music, states, volumes.
 *
 * Events are carried out on a thread of their own, as in Wwise, so that neither loading nor decoding holds up the game.
 */
class CAkAudioMgr
{
public:
    CAkAudioMgr(void) = default;
    ~CAkAudioMgr(void) { Term(); }

    CAkAudioMgr(const CAkAudioMgr&) = delete;
    CAkAudioMgr& operator=(const CAkAudioMgr&) = delete;

    /** @brief Returns at once; the banks are read on the engine's thread, and events posted before that is done wait. */
    void Init(const AkInitSettings& Settings);
    void Term(void);

    /** @brief The number is the hash of the event's name in small letters. */
    void PostEvent(uint32_t EventId);
    void StopMusic(float Seconds) { m_Engine.FadeOutMusic(Seconds); }

    /** @brief Without threads and without a device, for tests: loads, and carries events out at once. */
    bool InitOffline(const AkInitSettings& Settings);
    CAkLEngine& GetEngine(void) noexcept { return m_Engine; }

private:
    void Run(void);
    bool Load(void);
    void HandleEvent(uint32_t EventId, uint32_t Depth = 0);
    void PlaySound(const CAkSound& Sound);

    /** @brief Starts what the states choose, if it is not playing already. */
    void UpdateMusic(void);
    uint32_t ChooseMusic(const CAkMusicSwitchCntr& Switch) const;
    std::unique_ptr<CAkMusicRenderer> CreateMusic(uint32_t PlaylistId);

    /** @brief The node of that number if it is a T, else null. */
    template <typename T>
    const T* FindNode(uint32_t Id) const
    {
        return dynamic_cast<const T*>(m_Index.m_Nodes.Find(Id));
    }

    bool AddPart(uint32_t SegmentId, std::vector<AkMusicPart>& Parts);

    /** @brief Decoded samples, kept; null when there are none. */
    std::shared_ptr<const AkPcm> GetPcm(const AkBankSourceData& Source);

    AkInitSettings m_Settings;
    AkVorbisCodebookMgr m_Codebooks;
    CAkAudioLibIndex m_Index;
    CAkBankMgr m_Banks{ m_Index };
    CAkLEngine m_Engine;
    CAkSinkXAudio2 m_Sink;

    std::thread m_Thread;
    std::mutex m_Mutex;
    std::condition_variable m_HasWork;
    std::deque<uint32_t> m_Events;
    bool m_bIsEnding = false;
    bool m_bIsOffline = false;

    std::unordered_map<uint32_t, std::shared_ptr<const AkPcm>> m_Pcm; // by source
    std::unordered_map<uint32_t, uint32_t> m_States;                  // by group
    uint32_t m_MusicSwitchId = 0;                                     // 0: the music system is off
    uint32_t m_MusicId = 0;                                           // the playlist that was started last
    std::set<AkActionKind> m_UnknownActions;                             // said once each
};
