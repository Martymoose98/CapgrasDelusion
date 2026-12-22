#include "wwise/CAkAudioMgr.h"

#include <algorithm>
#include <cmath>

#include <Windows.h>

#include "capgras/Log.h"

static int64_t ToFrames(double Milliseconds) noexcept
{
    return std::llround(Milliseconds * kAkSampleRate / kAkMillisecondsPerSecond);
}

// ---- Start, end and the thread ---------------------------------------------------------------------------------------------------

void CAkAudioMgr::Init(const AkInitSettings& Settings)
{
    m_Settings = Settings;
    m_Thread = std::thread(&CAkAudioMgr::Run, this);
}

bool CAkAudioMgr::InitOffline(const AkInitSettings& Settings)
{
    m_Settings = Settings;

    return Load();
}

void CAkAudioMgr::Term(void)
{
    m_bIsEnding = true;

    if (m_Thread.joinable())
    {
        m_Thread.join();
    }

    m_Sink.Stop();
    m_Media.Stop();
    m_Pending.clear();
    m_Paused.clear();
    m_Renderer.Clear();
}

bool CAkAudioMgr::Load(void)
{
    if (!m_Codebooks.Load(m_Settings.m_ProgramPath) || !m_Banks.OpenPackages(m_Settings.m_SoundFolder, m_Settings.m_Language) ||
        !m_Banks.LoadAllBanks())
    {
        return false;
    }

    capgras::Log("sound: %zu banks, %zu events, %zu actions, %zu nodes, %zu buses", m_Banks.GetBankCount(), m_Index.m_Events.GetCount(),
                 m_Index.m_Actions.GetCount(), m_Index.m_Nodes.GetCount(), m_Index.m_Buses.GetCount());

    return true;
}

void CAkAudioMgr::Run(void)
{
    SetThreadDescription(GetCurrentThread(), L"AK::EventManager");
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL); // 0x1409A8FB0 (read)

    Load(); // without banks the game goes on in silence; every event ends at once
    m_Media.StartThread();
    const bool HasDevice = m_Sink.Start();
    std::vector<float> Samples(size_t{ kAkFramesPerTick } * kAkOutputChannels);

    while (!m_bIsEnding)
    {
        // Without a device time goes on all the same, so that events come to their ends.
        const bool HasRoom = HasDevice && m_Sink.WaitForRoom(kAkMillisecondsPerTick);

        if (HasDevice && !HasRoom)
        {
            continue;
        }

        if (!HasDevice)
        {
            Sleep(kAkMillisecondsPerTick);
        }

        Perform(Samples.data());

        if (HasDevice)
        {
            m_Sink.Submit(Samples);
        }
    }
}

// ---- The game's side -------------------------------------------------------------------------------------------------------------

void CAkAudioMgr::Post(Message Content)
{
    const std::lock_guard Lock(m_QueueMutex);
    m_Queue.push_back(std::move(Content));
}

AkPlayingId CAkAudioMgr::PostEvent(uint32_t EventId, AkGameObjectId ObjectId, uint32_t Flags, AkCallbackFunc pCallback, void* pCookie)
{
    CAkPlayingMgr::Entry Values;
    Values.m_EventId = EventId;
    Values.m_ObjectId = ObjectId;
    Values.m_Flags = Flags;
    Values.m_pCallback = pCallback;
    Values.m_pCookie = pCookie;

    const AkPlayingId PlayingId = ++m_LastPlayingId;
    m_PlayingMgr.AddPlayingId(PlayingId, Values);
    Post(MsgEvent{ EventId, ObjectId, PlayingId });

    return PlayingId;
}

void CAkAudioMgr::ExecuteActionOnEvent(uint32_t EventId, AkActionKind Kind, AkGameObjectId ObjectId, uint32_t Milliseconds,
                                       AkCurveInterpolation Curve, AkPlayingId PlayingId)
{
    Post(MsgEventAction{ EventId, Kind, ObjectId, Milliseconds, Curve, PlayingId });
}

void CAkAudioMgr::RenderAudio(void)
{
    const std::lock_guard Lock(m_QueueMutex);
    m_Queue.push_back(MsgRenderAudio{});
    ++m_RenderCount;
}

// ---- The engine's step -----------------------------------------------------------------------------------------------------------

void CAkAudioMgr::Perform(float* Output)
{
    ProcessMsgQueue();
    ProcessPending();
    const std::vector<std::unique_ptr<CAkPBI>> Ended = m_Renderer.Render(Output, m_Tick, m_RTPCMgr);
    ++m_Tick;

    for (const std::unique_ptr<CAkPBI>& Sound : Ended)
    {
        // What comes next is started first, so that the event is not over in between.
        if (Sound->GetContinuation() && !Sound->WasStopped())
        {
            Sound->GetContinuation()->Release(*this);
        }

        m_PlayingMgr.RemoveSound(Sound->GetPlayingId());
    }
}

void CAkAudioMgr::ProcessMsgQueue(void)
{
    std::unique_lock Lock(m_QueueMutex);

    while (m_RenderCount != 0)
    {
        const Message Content = std::move(m_Queue.front());
        m_Queue.pop_front();
        m_RenderCount -= std::holds_alternative<MsgRenderAudio>(Content) ? 1 : 0;

        // The game may go on posting meanwhile.
        Lock.unlock();
        std::visit([this](const auto& Msg) { Handle(Msg); }, Content);
        Lock.lock();
    }
}

void CAkAudioMgr::Handle(const MsgEvent& Msg)
{
    EnqueueActionsOf(Msg.m_EventId, Msg.m_PlayingId, m_Registry.Find(Msg.m_ObjectId));
    m_PlayingMgr.RemoveAction(Msg.m_PlayingId); // the event itself
}

void CAkAudioMgr::EnqueueActionsOf(uint32_t EventId, AkPlayingId PlayingId, const std::shared_ptr<CAkRegisteredObj>& Object)
{
    const CAkEvent* Event = m_Index.m_Events.Find(EventId);

    if (Event == nullptr)
    {
        return;
    }

    for (const uint32_t ActionId : Event->GetActions())
    {
        CAkAction* Action = m_Index.m_Actions.Find(ActionId);

        // An action on an object's sounds needs the object (0x140991480, read).
        if (Action == nullptr || (Action->IsForObject() && !Object))
        {
            continue;
        }

        AkPendingAction Pending;
        Pending.m_pAction = Action;
        Pending.m_PlayingId = PlayingId;
        Pending.m_pObject = Action->IsForObject() ? Object : nullptr;
        EnqueueAction(std::move(Pending));
    }
}

void CAkAudioMgr::EnqueueAction(AkPendingAction Pending, uint64_t ExtraFrames)
{
    m_PlayingMgr.AddAction(Pending.m_PlayingId);

    const uint64_t DelayFrames = Pending.m_pAction->GetDelayFrames() + ExtraFrames;
    const auto DelayTicks = static_cast<uint32_t>(DelayFrames / kAkFramesPerTick);
    Pending.m_LaunchTick = m_Tick + DelayTicks;
    Pending.m_LaunchFrame = static_cast<uint32_t>(DelayFrames % kAkFramesPerTick);

    if (DelayTicks == 0)
    {
        ExecuteAction(Pending);
    }
    else
    {
        InsertPending(std::move(Pending));
    }
}

/** @brief Behind all that have the same time. 0x14098FC40 (read). */
void CAkAudioMgr::InsertPending(AkPendingAction Pending)
{
    const auto IsLater = [&Pending](const AkPendingAction& Other) { return Other.m_LaunchTick > Pending.m_LaunchTick; };
    m_Pending.insert(std::find_if(m_Pending.begin(), m_Pending.end(), IsLater), std::move(Pending));
}

void CAkAudioMgr::ExecuteAction(const AkPendingAction& Pending)
{
    Pending.m_pAction->Execute(*this, Pending);
    m_PlayingMgr.RemoveAction(Pending.m_PlayingId);
}

void CAkAudioMgr::ProcessPending(void)
{
    while (!m_Pending.empty() && m_Pending.front().m_LaunchTick <= m_Tick)
    {
        const AkPendingAction Pending = std::move(m_Pending.front());
        m_Pending.pop_front();
        ExecuteAction(Pending);
    }
}

// ---- Acting on what waits --------------------------------------------------------------------------------------------------------

template <typename Condition>
void CAkAudioMgr::ExecuteOnPending(AkActionKind Kind, bool IsMaster, const Condition& IsMeant)
{
    const auto Forget = [this, &IsMeant](const AkPendingAction& Pending)
    {
        if (!IsMeant(Pending))
        {
            return false;
        }

        m_PlayingMgr.RemoveAction(Pending.m_PlayingId);

        return true;
    };

    switch (Kind)
    {
    case AkActionKind::Stop:
        m_Pending.remove_if(Forget);
        m_Paused.remove_if(Forget);
        break;

    case AkActionKind::Pause:
        for (AkPendingAction& Paused : m_Paused)
        {
            Paused.m_PauseCount += IsMeant(Paused) ? 1 : 0;
        }

        for (auto Next = m_Pending.begin(); Next != m_Pending.end();)
        {
            const auto Current = Next++;

            if (IsMeant(*Current))
            {
                Current->m_PauseTick = m_Tick;
                Current->m_PauseCount = 0;
                m_Paused.splice(m_Paused.end(), m_Pending, Current);
            }
        }

        break;

    case AkActionKind::Resume:
        for (auto Next = m_Paused.begin(); Next != m_Paused.end();)
        {
            const auto Current = Next++;

            if (!IsMeant(*Current))
            {
                continue;
            }

            if (!IsMaster && Current->m_PauseCount != 0)
            {
                --Current->m_PauseCount;
                continue;
            }

            // It has as long to wait as it had when it was paused (0x140994960, read).
            Current->m_LaunchTick += m_Tick - Current->m_PauseTick;
            InsertPending(std::move(*Current));
            m_Paused.erase(Current);
        }

        break;

    default:
        break;
    }
}

void CAkAudioMgr::ExecuteOnPending(const AkActionParams& Params)
{
    const auto IsMeant = [this, &Params](const AkPendingAction& Pending)
    {
        const AkNodeRef& Target = Pending.m_pAction->GetTarget();
        const CAkParameterNodeBase* Node = !Target.m_bIsBus ? m_Index.m_Nodes.Find(Target.m_Id) : nullptr;

        return Params.Matches(Node, Pending.m_pObject.get(), Pending.m_PlayingId);
    };

    ExecuteOnPending(Params.m_Kind, Params.m_bIsMaster, IsMeant);
}

/**
 * @brief Everything that an event's play actions could have started, and the waiting ones among its actions. 0x140990DF0 (read).
 *
 * In retail "break" and "release" are for loops and envelopes, which are not built.
 */
void CAkAudioMgr::ExecuteOnEvent(const CAkEvent& Event, const AkActionParams& Params, uint32_t Depth)
{
    static constexpr uint32_t kMaxDepth = 8; // ours: an event that plays itself would never end

    for (const uint32_t ActionId : Event.GetActions())
    {
        const CAkAction* Action = m_Index.m_Actions.Find(ActionId);

        if (Action == nullptr)
        {
            continue;
        }

        if (Action->GetKind() == AkActionKind::Play)
        {
            AkActionParams OnNode = Params;
            OnNode.m_Target = Action->GetTarget();
            ExecuteOnSounds(OnNode);
            ExecuteOnPending(OnNode);
            continue;
        }

        const CAkEvent* Inner = Action->GetKind() == AkActionKind::PlayEvent ? m_Index.m_Events.Find(Action->GetTarget().m_Id) : nullptr;

        if (Inner != nullptr && Depth < kMaxDepth)
        {
            ExecuteOnEvent(*Inner, Params, Depth + 1);
        }

        ExecuteOnPending(Params.m_Kind, false,
                         [ActionId, &Params](const AkPendingAction& Pending)
                         {
                             const bool IsOfEvent = Params.m_PlayingId == kAkInvalidPlayingId || Params.m_PlayingId == Pending.m_PlayingId;

                             return Pending.m_pAction->GetId() == ActionId && IsOfEvent;
                         });
    }
}

void CAkAudioMgr::Handle(const MsgEventAction& Msg)
{
    const CAkEvent* Event = m_Index.m_Events.Find(Msg.m_EventId);
    const std::shared_ptr<CAkRegisteredObj> Object = m_Registry.Find(Msg.m_ObjectId);

    if (Event == nullptr || (!Object && Msg.m_ObjectId != kAkInvalidGameObject))
    {
        return;
    }

    AkActionParams Params;
    Params.m_Kind = Msg.m_Kind;
    Params.m_pObject = Object.get();
    Params.m_PlayingId = Msg.m_PlayingId;
    Params.m_TransitionTime = Msg.m_Milliseconds;
    Params.m_Curve = Msg.m_Curve;
    ExecuteOnEvent(*Event, Params, 0);
}

void CAkAudioMgr::Handle(const MsgStopAll& Msg)
{
    const std::shared_ptr<CAkRegisteredObj> Object = m_Registry.Find(Msg.m_ObjectId);

    if (Object || Msg.m_ObjectId == kAkInvalidGameObject)
    {
        AkActionParams Params;
        Params.m_pObject = Object.get();
        ExecuteOnSounds(Params);
        ExecuteOnPending(Params);
    }
}

// ---- What actions ask for --------------------------------------------------------------------------------------------------------

CAkNodeModifiers* CAkAudioMgr::FindModifiers(const AkNodeRef& Target)
{
    if (Target.m_bIsBus)
    {
        CAkBus* Bus = m_Index.m_Buses.Find(Target.m_Id);

        return Bus != nullptr ? &Bus->GetModifiers() : nullptr;
    }

    CAkParameterNodeBase* Node = m_Index.m_Nodes.Find(Target.m_Id);

    return Node != nullptr ? &Node->GetModifiers() : nullptr;
}

bool CAkAudioMgr::PlayNode(const AkNodeRef& Target, const AkPlayParams& Params)
{
    const CAkParameterNodeBase* Node = !Target.m_bIsBus ? m_Index.m_Nodes.Find(Target.m_Id) : nullptr;
    const float Delay = Node != nullptr ? Node->ChooseInitialDelay({ m_RTPCMgr, Params.m_Cause.GetObjectId(), m_Tick }) : 0.0f;

    if (Delay <= 0.0f)
    {
        return StartNode(Target, Params);
    }

    // The delay counts from the frame on which the node would have started.
    AkPendingAction Pending = Params.m_Cause;
    Pending.m_pOwnAction = std::make_shared<CAkActionPlayAndContinue>(Target, Params);
    Pending.m_pAction = Pending.m_pOwnAction.get();
    Pending.m_PauseCount = 0;

    if (Params.m_Continuation)
    {
        Params.m_Continuation->AddUser();
    }

    const uint64_t DelayFrames = static_cast<uint64_t>(std::llround(double{ Delay } * kAkSampleRate)) + Params.m_Cause.m_LaunchFrame;
    EnqueueAction(std::move(Pending), DelayFrames);

    return true;
}

bool CAkAudioMgr::StartNode(const AkNodeRef& Target, const AkPlayParams& Params)
{
    CAkParameterNodeBase* Node = !Target.m_bIsBus ? m_Index.m_Nodes.Find(Target.m_Id) : nullptr;

    return Node != nullptr && Node->PlayInternal(*this, Params);
}

bool CAkAudioMgr::PlaySound(const CAkSound& Sound, const AkPlayParams& Params)
{
    static constexpr uint32_t kPluginKindMask = 0xF;
    static constexpr uint32_t kSourcePlugin = 2;

    const AkBankSourceData& Data = Sound.GetSource();
    std::shared_ptr<const AkMedia> Media;

    if ((Data.m_PluginId & kPluginKindMask) == kSourcePlugin)
    {
        const CAkFxBase* Fx = m_Index.m_CustomFx.Find(Data.m_SourceId);
        Media = Fx != nullptr ? Fx->CreateSource() : nullptr;
    }
    else
    {
        Media = m_Media.Get(Data);
    }

    auto Source = std::make_unique<CAkFileSource>(std::move(Media), Sound.GetProps().GetInt(AkPropId_Loop, 1));
    CAkPBI& Playing = m_Renderer.Add(std::make_unique<CAkPBI>(Sound, std::move(Source), Sound.ChooseRangedParameters(), Params));
    Playing.FadeIn(Params.m_FadeTime, Params.m_FadeCurve, m_Tick);

    if (Params.m_Continuation)
    {
        Params.m_Continuation->AddUser();
    }

    return true;
}

/** @brief Ours plays the one switch container that all of the game's music is below. */
bool CAkAudioMgr::PlayMusic(const CAkMusicNode& Node, const AkPlayParams& Params)
{
    if (Node.GetType() != AkHircType::MusicSwitchCntr)
    {
        capgras::NotBuilt(0x140A371D0, "music that is played by itself, without the switch container");
        return false;
    }

    m_MusicSwitchId = Node.GetId();
    m_MusicParams = Params;
    UpdateMusic();
    m_MusicParams.m_Cause.m_LaunchFrame = 0; // what states choose later starts with a tick

    return true;
}

void CAkAudioMgr::SetState(uint32_t GroupId, uint32_t StateId)
{
    const std::optional<uint32_t> Milliseconds = m_StateMgr.SetState(GroupId, StateId);

    if (!Milliseconds)
    {
        return;
    }

    const auto [First, Last] = m_Index.m_StateUsers.equal_range(GroupId);

    for (auto User = First; User != Last; ++User)
    {
        CAkNodeModifiers* Modifiers = FindModifiers(User->second);

        for (const AkStateGroupChunk& Group : Modifiers != nullptr ? Modifiers->GetStateGroups() : std::vector<AkStateGroupChunk>())
        {
            const auto IsNew = [StateId](const auto& State) { return State.first == StateId; };
            const auto Found = std::find_if(Group.m_States.begin(), Group.m_States.end(), IsNew);

            if (Group.m_GroupId == GroupId)
            {
                const CAkState* State = Found != Group.m_States.end() ? m_Index.m_States.Find(Found->second) : nullptr;
                Modifiers->SetState(GroupId, State, *Milliseconds, m_Tick);
            }
        }
    }

    UpdateMusic();
}

void CAkAudioMgr::Handle(const MsgUnregister& Msg)
{
    m_Registry.UnregisterObject(Msg.m_ObjectId);
    m_SwitchMgr.RemoveObject(Msg.m_ObjectId);
}

void CAkAudioMgr::Handle(const MsgRTPC& Msg)
{
    m_RTPCMgr.SetValue(Msg.m_ValueId, Msg.m_ObjectId, AkValueMeaning::Independent, Msg.m_Value, Msg.m_Milliseconds, Msg.m_Curve, m_Tick);
}

// ---- Music -----------------------------------------------------------------------------------------------------------------------

/** @brief Goes down the tree, one state group per level: the branch of the state itself, or the one for any state. */
uint32_t CAkAudioMgr::ChooseMusic(const CAkMusicSwitchCntr& Switch) const
{
    static constexpr uint32_t kFirstChildMask = 0xFFFF;
    static constexpr uint32_t kChildCountShift = 16;

    const std::vector<AkDecisionTreeNode>& Tree = Switch.GetTree();
    size_t Current = 0;

    for (const CAkMusicSwitchCntr::Argument& Level : Switch.GetArguments())
    {
        if (Current >= Tree.size())
        {
            return 0;
        }

        const uint32_t Wanted = m_StateMgr.GetState(Level.m_GroupId);
        const size_t First = Tree[Current].m_Target & kFirstChildMask;
        const size_t End = First + (Tree[Current].m_Target >> kChildCountShift);
        size_t Best = Tree.size();

        for (size_t Child = First; Child < End && Child < Tree.size(); ++Child)
        {
            const uint32_t Key = Tree[Child].m_Key;
            Best = Key == Wanted || (Key == 0 && Best == Tree.size()) ? Child : Best;
        }

        Current = Best;
    }

    return Current < Tree.size() ? Tree[Current].m_Target : 0;
}

void CAkAudioMgr::UpdateMusic(void)
{
    const CAkMusicSwitchCntr* Switch = FindNode<CAkMusicSwitchCntr>(m_MusicSwitchId);

    if (Switch == nullptr)
    {
        return;
    }

    const uint32_t Chosen = ChooseMusic(*Switch);

    if (Chosen == m_MusicId)
    {
        return;
    }

    m_MusicId = Chosen;

    AkActionParams Old;
    Old.m_Target.m_Id = m_MusicSwitchId;
    ExecuteOnSounds(Old);

    if (std::unique_ptr<CAkMusicRenderer> Music = Chosen != 0 ? CreateMusic(Chosen, Switch->GetTotalVolumeDb()) : nullptr)
    {
        m_Renderer.Add(std::make_unique<CAkPBI>(*Switch, std::move(Music), AkSoundParams(), m_MusicParams));
    }
}

bool CAkAudioMgr::AddPart(uint32_t SegmentId, float SwitchVolumeDb, std::vector<AkMusicPart>& Parts)
{
    const CAkMusicSegment* Segment = FindNode<CAkMusicSegment>(SegmentId);

    if (Segment == nullptr)
    {
        return false;
    }

    AkMusicPart Part;
    Part.m_Duration = ToFrames(Segment->GetExitCue()) - ToFrames(Segment->GetEntryCue());

    for (const uint32_t TrackId : Segment->GetChildren())
    {
        const CAkMusicTrack* Track = FindNode<CAkMusicTrack>(TrackId);

        if (Track == nullptr)
        {
            continue;
        }

        // What is above the switch container is added while it plays.
        const float Gain = AkDecibelsToGain(Track->GetTotalVolumeDb() - SwitchVolumeDb);

        for (const AkTrackSrcInfo& Clip : Track->GetPlaylist())
        {
            for (const AkBankSourceData& Source : Track->GetSources())
            {
                if (Source.m_SourceId != Clip.m_SourceId)
                {
                    continue;
                }

                const int64_t SourceStart = ToFrames(Clip.m_BeginTrim);
                const int64_t Start = ToFrames(Clip.m_PlayAt + Clip.m_BeginTrim - Segment->GetEntryCue());
                int64_t Length = ToFrames(Clip.m_SourceDuration + Clip.m_EndTrim) - SourceStart;

                // The files round their times, so that a clip can end a frame before its segment, which would tick at every loop.
                Length += Start + Length == Part.m_Duration - 1 ? 1 : 0;
                Part.m_Clips.push_back({ m_Media.Get(Source), Start, SourceStart, Length, Gain });
                break;
            }
        }
    }

    Parts.push_back(std::move(Part));

    return true;
}

/** @brief Turns the playlist's lines, a tree written down from the top, into steps. */
static AkMusicStep BuildStep(const std::vector<AkMusicRanSeqPlaylistItem>& Items, size_t& Index, std::vector<uint32_t>& Segments)
{
    AkMusicStep Step;

    if (Index >= Items.size())
    {
        return Step;
    }

    const AkMusicRanSeqPlaylistItem& Item = Items[Index];
    ++Index;
    Step.m_LoopCount = static_cast<uint32_t>(Item.m_LoopCount);

    if (Item.m_ChildCount == 0)
    {
        Step.m_Part = Segments.size();
        Segments.push_back(Item.m_SegmentId);
        return Step;
    }

    if (Item.m_Order != 0)
    {
        capgras::Log("not built yet: music playlists in random order or one step at a time");
    }

    for (uint32_t Child = 0; Child < Item.m_ChildCount && Index < Items.size(); ++Child)
    {
        Step.m_Children.push_back(BuildStep(Items, Index, Segments));
    }

    return Step;
}

std::unique_ptr<CAkMusicRenderer> CAkAudioMgr::CreateMusic(uint32_t PlaylistId, float SwitchVolumeDb)
{
    const CAkMusicRanSeqCntr* Playlist = FindNode<CAkMusicRanSeqCntr>(PlaylistId);

    if (Playlist == nullptr)
    {
        return nullptr;
    }

    std::vector<uint32_t> Segments;
    std::vector<AkMusicPart> Parts;
    size_t Index = 0;
    AkMusicStep Order = BuildStep(Playlist->GetPlaylist(), Index, Segments);

    for (const uint32_t Segment : Segments)
    {
        if (!AddPart(Segment, SwitchVolumeDb, Parts))
        {
            return nullptr;
        }
    }

    return std::make_unique<CAkMusicRenderer>(std::move(Parts), std::move(Order));
}
