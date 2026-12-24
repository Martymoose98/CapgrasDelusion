#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <variant>

#include "wwise/AkERPatterns.h"
#include "wwise/AkVorbisDecoder.h"
#include "wwise/CAkBankMgr.h"
#include "wwise/CAkContainers.h"
#include "wwise/CAkMediaCache.h"
#include "wwise/CAkMusicNode.h"
#include "wwise/CAkMusicRenderer.h"
#include "wwise/CAkPlayingMgr.h"
#include "wwise/CAkPositionRepository.h"
#include "wwise/CAkRTPCMgr.h"
#include "wwise/CAkRegistryMgr.h"
#include "wwise/CAkSinkFile.h"
#include "wwise/CAkSinkXAudio2.h"
#include "wwise/CAkStateMgr.h"
#include "wwise/CAkURenderer.h"

/** @brief What the engine needs to know to start. */
struct AkInitSettings
{
    std::string m_SoundFolder; // with the packages, ending in a slash
    std::string m_ProgramPath; // the game's program, for the codebooks in it
    std::string m_Language;    // of the voices, as the packages name it
    std::string m_OutputFile;  // a WAV file that gets what the speakers would; empty for the speakers. Ours, for tests
};

/**
 * @brief The heart of the sound engine: a queue of what the game wants, the actions that wait for their time, and a step that carries both
 * out and then mixes. After Wwise's class of that name, whose one object is at 0x145227DE8; the calls of AK::SoundEngine are its public
 * ones.
 *
 * The game's calls only put messages into the queue. They are carried out on the engine's own thread, "AK::EventManager", and only up to
 * the last call of RenderAudio, so that what the game does in one frame is heard together (0x140991480, read).
 */
class CAkAudioMgr final : private CAkMusicHost
{
public:
    CAkAudioMgr(void) = default;
    ~CAkAudioMgr(void) override { Term(); }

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

    /** @brief Where an object is, or a listener. What makes no sense is not taken. 0x14097A700 and 0x14097A720 (read). */
    void SetPosition(AkGameObjectId Id, const AkTransform& Transform)
    {
        if (Transform.IsValid())
        {
            Post(MsgPosition{ Id, Transform });
        }
    }

    /** @brief How much higher than usual the sounds of an object are, 1200 to the octave. Ours. */
    void SetPitch(AkGameObjectId Id, float Cents) { Post(MsgPitch{ Id, Cents }); }

    /**
     * @brief The object with whose ears everything is heard. 0x140979E30 (read).
     *
     * Differs from retail on purpose: there it can be several. The game names one.
     */
    void SetDefaultListener(AkGameObjectId Id) { Post(MsgListener{ Id }); }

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

    /**
     * @brief What an event has started goes on from there, or begins there if it is not heard yet; not for music. Wwise has a call like it,
     * SeekOnEvent; whether the game uses that was not looked for.
     */
    void SeekOnEvent(AkPlayingId PlayingId, uint32_t Milliseconds) { Post(MsgSeek{ PlayingId, Milliseconds }); }

    /** @param ObjectId kAkInvalidGameObject for everything */
    void StopAll(AkGameObjectId ObjectId = kAkInvalidGameObject) { Post(MsgStopAll{ ObjectId }); }

    /**
     * @brief Moves a value that sounds can follow. 0x14097A890 (inferred from its message).
     * @param ValueId the hash of its name in small letters
     * @param ObjectId kAkInvalidGameObject for everything
     */
    void SetRTPCValue(uint32_t ValueId, float Value, AkGameObjectId ObjectId = kAkInvalidGameObject, uint32_t Milliseconds = 0,
                      AkCurveInterpolation Curve = AkCurveInterpolation::Linear)
    {
        Post(MsgRTPC{ ValueId, Value, ObjectId, Milliseconds, Curve });
    }

    void SetSwitch(uint32_t GroupId, uint32_t SwitchId, AkGameObjectId ObjectId) { Post(MsgSwitch{ GroupId, SwitchId, ObjectId }); }
    void PostState(uint32_t GroupId, uint32_t StateId) { Post(MsgState{ GroupId, StateId }); }

    /** @brief Lets the engine have all messages so far. Once a frame. 0x140993150 (inferred from the queue's side). */
    void RenderAudio(void);

    const CAkPlayingMgr& GetPlayingMgr(void) const noexcept { return m_PlayingMgr; }

    /** @brief For events posted with AkCallback_EnableGetSourcePlayPosition. AK::SoundEngine::GetSourcePlayPosition, 0x1409747E0 (read). */
    std::optional<int32_t> GetSourcePlayPosition(AkPlayingId Id, bool IsExtrapolated) const
    {
        return m_Positions.GetSourcePlayPosition(Id, IsExtrapolated, CAkPositionRepository::Clock::now());
    }

    // ---- For tests: without threads and without a device

    bool InitOffline(const AkInitSettings& Settings);

    /** @brief One step: messages, waiting actions, then kAkFramesPerTick frames of two channels. 0x140990860 (read). */
    void Perform(float* Output);

    size_t GetSoundCount(void) const noexcept { return m_Renderer.GetCount(); }
    size_t GetMusicCount(void) const noexcept { return m_Music.GetCount(); }
    size_t GetPendingCount(void) const noexcept { return m_Pending.size(); }

    // ---- For actions, on the engine's thread

    uint32_t GetTick(void) const noexcept { return m_Tick; }

    /** @brief Starts a node, after its initial delay if it has one. False when there is nothing to start. 0x1409C2270 (read). */
    bool PlayNode(const AkNodeRef& Target, const AkPlayParams& Params);

    /**
     * @brief The same, that many frames from the start of this step. Always true: whether there is anything to start is seen then.
     * @param IsOwnDelay the wait is the node's initial delay, which does not come once more
     */
    bool PlayNodeLater(const AkNodeRef& Target, const AkPlayParams& Params, uint64_t DelayFrames, bool IsOwnDelay);

    /** @brief The same without the delay. */
    bool StartNode(const AkNodeRef& Target, const AkPlayParams& Params);
    bool PlaySound(const CAkSound& Sound, const AkPlayParams& Params);
    bool PlayMusic(const CAkMusicNode& Node, const AkPlayParams& Params) { return m_Music.Play(Node, Params); }

    /** @brief All actions of an event, each at its time. 0x14098F880 (read). */
    void EnqueueActionsOf(uint32_t EventId, AkPlayingId PlayingId, const std::shared_ptr<CAkRegisteredObj>& Object);

    void ExecuteOnSounds(const AkActionParams& Params);

    /** @brief Fades one sound out. False when it is not there any more. */
    bool StopSound(uint64_t Number, uint32_t Milliseconds, AkCurveInterpolation Curve);

    /** @brief The same for actions that wait. 0x140993ED0, 0x140990380 and 0x140993630 (read). */
    void ExecuteOnPending(const AkActionParams& Params);

    /** @brief Null when there is no such node or bus. */
    CAkNodeModifiers* FindModifiers(const AkNodeRef& Target);

    void SetState(uint32_t GroupId, uint32_t StateId);
    const CAkStateMgr& GetStateMgr(void) const noexcept { return m_StateMgr; }
    CAkSwitchMgr& GetSwitchMgr(void) noexcept { return m_SwitchMgr; }
    CAkRTPCMgr& GetRTPCMgr(void) noexcept { return m_RTPCMgr; }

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

    struct MsgPosition
    {
        AkGameObjectId m_ObjectId;
        AkTransform m_Transform;
    };

    struct MsgPitch
    {
        AkGameObjectId m_ObjectId;
        float m_Cents;
    };

    struct MsgListener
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

    struct MsgSeek
    {
        AkPlayingId m_PlayingId;
        uint32_t m_Milliseconds;
    };

    struct MsgStopAll
    {
        AkGameObjectId m_ObjectId;
    };

    struct MsgRTPC
    {
        uint32_t m_ValueId;
        float m_Value;
        AkGameObjectId m_ObjectId;
        uint32_t m_Milliseconds;
        AkCurveInterpolation m_Curve;
    };

    struct MsgSwitch
    {
        uint32_t m_GroupId;
        uint32_t m_SwitchId;
        AkGameObjectId m_ObjectId;
    };

    struct MsgState
    {
        uint32_t m_GroupId;
        uint32_t m_StateId;
    };

    using Message = std::variant<MsgRenderAudio, MsgRegister, MsgUnregister, MsgPosition, MsgPitch, MsgListener, MsgEvent,
                                 MsgEventAction, MsgSeek, MsgStopAll, MsgRTPC, MsgSwitch, MsgState>;
    using PendingList = std::list<AkPendingAction>;

    void Run(void);

    /** @brief Plays into Sink until the end, one step after the other. */
    template <typename T>
    void Play(T& Sink);

    /** @brief Without a device time goes on all the same, so that events come to their ends. */
    void PlaySilently(void);
    bool Load(void);

    /** @brief Null when it is not in the banks, or not built. */
    std::unique_ptr<CAkEffect> CreateEffect(const AkFxSlot& Slot);

    /** @brief A sound with the effects of its node. */
    CAkPBI& StartSound(const CAkParameterNodeBase& Node, std::unique_ptr<CAkVPLSrc> Source, const AkPlayParams& Params);

    /** @brief The ears as they are now; at the origin as long as there are none. */
    CAkListener GetListener(void) const;

    /** @brief The values that follow the place of an object. 0x1409CE1D0 (read). */
    void UpdatePlace(const CAkRegisteredObj& Object);

    /** @brief Sets off, or shares, what a new sound follows. 0x1409EA990 (read). */
    void StartModulators(CAkPBI& Sound, const AkPlayParams& Params);

    /** @brief For a sound that has just begun: lets the next one of its run fade in when it comes to its end. 0x140A0F3F0 (read). */
    void PrepareCrossFade(CAkPBI& Sound);
    void Post(Message Content);

    /** @brief Everything up to the last RenderAudio. */
    void ProcessMsgQueue(void);
    void Handle(const MsgRenderAudio&) {}
    void Handle(const MsgRegister& Msg) { m_Registry.RegisterObject(Msg.m_ObjectId, Msg.m_Name); }
    void Handle(const MsgUnregister& Msg);
    void Handle(const MsgPosition& Msg);
    void Handle(const MsgPitch& Msg);
    void Handle(const MsgListener& Msg) { m_ListenerId = Msg.m_ObjectId; }
    void Handle(const MsgEvent& Msg);
    void Handle(const MsgEventAction& Msg);
    void Handle(const MsgSeek& Msg) { m_Renderer.Seek(Msg.m_PlayingId, Msg.m_Milliseconds); }
    void Handle(const MsgStopAll& Msg);
    void Handle(const MsgRTPC& Msg);
    void Handle(const MsgSwitch& Msg);
    void Handle(const MsgState& Msg) { SetState(Msg.m_GroupId, Msg.m_StateId); }

    void ExecuteOnEvent(const CAkEvent& Event, const AkActionParams& Params, uint32_t Depth);

    /** @brief At once, or into the list when the action has a delay. 0x14098F6D0 (read). */
    void EnqueueAction(AkPendingAction Pending, uint64_t ExtraFrames = 0);
    void InsertPending(AkPendingAction Pending);
    void ProcessPending(void);

    /** @brief Carries it out and forgets it. */
    void ExecuteAction(const AkPendingAction& Pending);

    /** @brief The same for what matches, whatever the way: by node or by the action's own number. */
    template <typename Condition>
    void ExecuteOnPending(AkActionKind Kind, bool IsMaster, const Condition& IsMeant);

    // ---- For the music

    uint32_t GetMusicTick(void) const override { return m_Tick; }
    uint32_t GetFadeTick(void) const override { return m_FadeTick; }
    const CAkParameterNodeBase* FindMusicNode(uint32_t Id) const override { return m_Index.m_Nodes.Find(Id); }
    uint32_t GetGroupValue(bool IsState, uint32_t GroupId, AkGameObjectId ObjectId) const override;
    std::shared_ptr<const AkMedia> PrepareFile(const AkBankSourceData& Source) override { return m_Media.Get(Source); }
    void PlayClip(const AkMusicClipStart& Start, const AkPlayParams& Params) override;

    AkInitSettings m_Settings;
    AkVorbisCodebookMgr m_Codebooks;
    AkERPatternMgr m_Patterns;
    CAkAudioLibIndex m_Index;
    CAkStateMgr m_StateMgr;
    CAkSwitchMgr m_SwitchMgr;
    CAkRTPCMgr m_RTPCMgr;
    CAkBankMgr m_Banks{ m_Index, m_StateMgr, m_RTPCMgr };
    CAkMediaCache m_Media{ m_Banks, m_Codebooks };
    CAkRegistryMgr m_Registry;
    AkGameObjectId m_ListenerId = kAkInvalidGameObject;
    CAkModulatorMgr m_Modulators;
    CAkPlayingMgr m_PlayingMgr;
    CAkPositionRepository m_Positions;
    CAkURenderer m_Renderer{ m_PlayingMgr };
    CAkLEngine m_LEngine{ [this](const AkFxSlot& Slot) { return CreateEffect(Slot); } };
    std::vector<CAkBus*> m_DuckingBuses;
    CAkMusicRenderer m_Music{ *this, m_PlayingMgr };
    CAkSinkXAudio2 m_Sink;
    CAkSinkFile m_FileSink;

    std::thread m_Thread;
    std::atomic<bool> m_bIsEnding = false;
    std::atomic<AkPlayingId> m_LastPlayingId = 0; // 0x145227E88

    std::mutex m_QueueMutex;
    std::deque<Message> m_Queue;
    uint32_t m_RenderCount = 0; // +0x7C: how many RenderAudio are in the queue

    uint64_t m_SoundCount = 0; // the last number that a sound has got

    uint32_t m_Tick = 0;     // +0x78
    uint32_t m_FadeTick = 0; // how far the fades have been moved on: m_Tick, or one more while the sounds are made
    PendingList m_Pending; // +0x28, by their ticks
    PendingList m_Paused;  // +0x50
};
