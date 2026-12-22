#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <variant>

#include "wwise/AkVorbisDecoder.h"
#include "wwise/CAkBankMgr.h"
#include "wwise/CAkMediaCache.h"
#include "wwise/CAkMusicNode.h"
#include "wwise/CAkMusicRenderer.h"
#include "wwise/CAkPlayingMgr.h"
#include "wwise/CAkRegistryMgr.h"
#include "wwise/CAkSinkXAudio2.h"
#include "wwise/CAkURenderer.h"

/** @brief What the engine needs to know to start. */
struct AkInitSettings
{
    std::string m_SoundFolder; // with the packages, ending in a slash
    std::string m_ProgramPath; // the game's program, for the codebooks in it
    std::string m_Language;    // of the voices, as the packages name it
};

/**
 * @brief The heart of the sound engine: a queue of what the game wants, the actions that wait for their time, and a step that carries both
 * out and then mixes. After Wwise's class of that name, whose one object is at 0x145227DE8; the calls of AK::SoundEngine are its public
 * ones.
 *
 * The game's calls only put messages into the queue. They are carried out on the engine's own thread, "AK::EventManager", and only up to
 * the last call of RenderAudio, so that what the game does in one frame is heard together (0x140991480, read).
 */
class CAkAudioMgr
{
public:
    CAkAudioMgr(void) = default;
    ~CAkAudioMgr(void) { Term(); }

    CAkAudioMgr(const CAkAudioMgr&) = delete;
    CAkAudioMgr& operator=(const CAkAudioMgr&) = delete;

    /**
     * @brief Returns at once; the banks are read on the engine's thread, and messages wait until that is done.
     *
     * Differs from retail on purpose: there the game waits for its banks.
     */
    void Init(const AkInitSettings& Settings);
    void Term(void);

    // ---- For the game, from any thread

    void RegisterGameObject(AkGameObjectId Id, const std::string& Name) { Post(MsgRegister{ Id, Name }); }
    void UnregisterGameObject(AkGameObjectId Id) { Post(MsgUnregister{ Id }); }

    /**
     * @brief 0x140975C90 (read). An event that is not there ends at once: retail answers 0 instead, but ours may still be loading.
     * @param EventId the hash of the event's name in small letters
     * @param Flags of AkCallbackType: what pCallback is to be told
     */
    AkPlayingId PostEvent(uint32_t EventId, AkGameObjectId ObjectId, uint32_t Flags = 0, AkCallbackFunc pCallback = nullptr,
                          void* pCookie = nullptr);

    /**
     * @brief Stops, pauses or resumes what an event has started. 0x140973880 (read).
     * @param ObjectId kAkInvalidGameObject for all
     * @param PlayingId 0 for all
     */
    void ExecuteActionOnEvent(uint32_t EventId, AkActionKind Kind, AkGameObjectId ObjectId, uint32_t Milliseconds,
                              AkCurveInterpolation Curve, AkPlayingId PlayingId = kAkInvalidPlayingId);

    /** @param ObjectId kAkInvalidGameObject for everything */
    void StopAll(AkGameObjectId ObjectId = kAkInvalidGameObject) { Post(MsgStopAll{ ObjectId }); }

    /** @brief Ours, until the music follows the game's fader: ends the music. */
    void StopMusic(float Seconds) { Post(MsgStopMusic{ static_cast<uint32_t>(Seconds * kAkMillisecondsPerSecond) }); }

    /** @brief Lets the engine have all messages so far. Once a frame. 0x140993150 (inferred from the queue's side). */
    void RenderAudio(void);

    const CAkPlayingMgr& GetPlayingMgr(void) const noexcept { return m_PlayingMgr; }

    // ---- For tests: without threads and without a device

    bool InitOffline(const AkInitSettings& Settings);

    /** @brief One step: messages, waiting actions, then kAkFramesPerTick frames of two channels. 0x140990860 (read). */
    void Perform(float* Output);

    size_t GetSoundCount(void) const noexcept { return m_Renderer.GetCount(); }
    size_t GetPendingCount(void) const noexcept { return m_Pending.size(); }

    // ---- For actions, on the engine's thread

    uint32_t GetTick(void) const noexcept { return m_Tick; }

    void PlayNode(const AkNodeRef& Target, const AkPendingAction& Cause, uint32_t FadeTime, AkCurveInterpolation FadeCurve);

    /** @brief All actions of an event, each at its time. 0x14098F880 (read). */
    void EnqueueActionsOf(uint32_t EventId, AkPlayingId PlayingId, const std::shared_ptr<CAkRegisteredObj>& Object);

    void ExecuteOnSounds(const AkActionParams& Params) { m_Renderer.Execute(Params, m_Tick); }

    /** @brief The same for actions that wait. 0x140993ED0, 0x140990380 and 0x140993630 (read). */
    void ExecuteOnPending(const AkActionParams& Params);

    /** @brief Null when there is no such node or bus. */
    CAkNodeModifiers* FindModifiers(const AkNodeRef& Target);

    void SetState(uint32_t GroupId, uint32_t StateId);
    void SetSwitch(uint32_t GroupId, uint32_t SwitchId, CAkRegisteredObj& Object);

private:
    struct MsgRenderAudio
    {
    };

    struct MsgRegister
    {
        AkGameObjectId m_ObjectId;
        std::string m_Name;
    };

    struct MsgUnregister
    {
        AkGameObjectId m_ObjectId;
    };

    struct MsgEvent
    {
        uint32_t m_EventId;
        AkGameObjectId m_ObjectId;
        AkPlayingId m_PlayingId;
    };

    struct MsgEventAction
    {
        uint32_t m_EventId;
        AkActionKind m_Kind;
        AkGameObjectId m_ObjectId;
        uint32_t m_Milliseconds;
        AkCurveInterpolation m_Curve;
        AkPlayingId m_PlayingId;
    };

    struct MsgStopAll
    {
        AkGameObjectId m_ObjectId;
    };

    struct MsgStopMusic
    {
        uint32_t m_Milliseconds;
    };

    using Message = std::variant<MsgRenderAudio, MsgRegister, MsgUnregister, MsgEvent, MsgEventAction, MsgStopAll, MsgStopMusic>;
    using PendingList = std::list<AkPendingAction>;

    void Run(void);
    bool Load(void);
    void Post(Message Content);

    /** @brief Everything up to the last RenderAudio. */
    void ProcessMsgQueue(void);
    void Handle(const MsgRenderAudio&) {}
    void Handle(const MsgRegister& Msg) { m_Registry.RegisterObject(Msg.m_ObjectId, Msg.m_Name); }
    void Handle(const MsgUnregister& Msg) { m_Registry.UnregisterObject(Msg.m_ObjectId); }
    void Handle(const MsgEvent& Msg);
    void Handle(const MsgEventAction& Msg);
    void Handle(const MsgStopAll& Msg);
    void Handle(const MsgStopMusic& Msg);

    void ExecuteOnEvent(const CAkEvent& Event, const AkActionParams& Params, uint32_t Depth);

    /** @brief At once, or into the list when the action has a delay. 0x14098F6D0 (read). */
    void EnqueueAction(AkPendingAction Pending);
    void InsertPending(AkPendingAction Pending);
    void ProcessPending(void);

    /** @brief Carries it out and forgets it. */
    void ExecuteAction(const AkPendingAction& Pending);

    /** @brief The same for what matches, whatever the way: by node or by the action's own number. */
    template <typename Condition>
    void ExecuteOnPending(AkActionKind Kind, bool IsMaster, const Condition& IsMeant);

    // ---- The music, still ours

    /** @brief Starts what the states choose, if it is not playing already. */
    void UpdateMusic(void);
    uint32_t ChooseMusic(const CAkMusicSwitchCntr& Switch) const;
    std::unique_ptr<CAkMusicRenderer> CreateMusic(uint32_t PlaylistId);
    bool AddPart(uint32_t SegmentId, std::vector<AkMusicPart>& Parts);

    /** @brief The node of that number if it is a T, else null. */
    template <typename T>
    const T* FindNode(uint32_t Id) const
    {
        return dynamic_cast<const T*>(m_Index.m_Nodes.Find(Id));
    }

    AkInitSettings m_Settings;
    AkVorbisCodebookMgr m_Codebooks;
    CAkAudioLibIndex m_Index;
    CAkBankMgr m_Banks{ m_Index };
    CAkMediaCache m_Media{ m_Banks, m_Codebooks };
    CAkRegistryMgr m_Registry;
    CAkPlayingMgr m_PlayingMgr;
    CAkURenderer m_Renderer{ m_PlayingMgr };
    CAkSinkXAudio2 m_Sink;

    std::thread m_Thread;
    std::atomic<bool> m_bIsEnding = false;
    std::atomic<AkPlayingId> m_LastPlayingId = 0; // 0x145227E88

    std::mutex m_QueueMutex;
    std::deque<Message> m_Queue;
    uint32_t m_RenderCount = 0; // +0x7C: how many RenderAudio are in the queue

    uint32_t m_Tick = 0;   // +0x78
    PendingList m_Pending; // +0x28, by their ticks
    PendingList m_Paused;  // +0x50

    std::unordered_map<uint32_t, uint32_t> m_States; // by group
    AkPendingAction m_MusicCause;                    // what has started the music system
    uint32_t m_MusicSwitchId = 0;                    // 0: the music system is off
    uint32_t m_MusicId = 0;                          // the playlist that was started last
};
