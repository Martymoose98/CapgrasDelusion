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
    m_Renderer.Render(Output, m_Tick);
    ++m_Tick;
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

void CAkAudioMgr::EnqueueAction(AkPendingAction Pending)
{
    m_PlayingMgr.AddAction(Pending.m_PlayingId);

    const uint32_t DelayFrames = Pending.m_pAction->GetDelayFrames();
    const uint32_t DelayTicks = DelayFrames / kAkFramesPerTick;
    Pending.m_LaunchTick = m_Tick + DelayTicks;
    Pending.m_LaunchFrame = DelayFrames % kAkFramesPerTick;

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

void CAkAudioMgr::PlayNode(const AkNodeRef& Target, const AkPendingAction& Cause, uint32_t FadeTime, AkCurveInterpolation FadeCurve)
{
    if (const CAkSound* Sound = FindNode<CAkSound>(Target.m_Id))
    {
        auto Source = std::make_unique<CAkFileSource>(m_Media.Get(Sound->GetSource()));
        auto Playing = std::make_unique<CAkPBI>(*Sound, std::move(Source), Sound->GetTotalVolumeDb(), Cause);
        m_Renderer.Add(std::move(Playing)).FadeIn(FadeTime, FadeCurve, m_Tick);
    }
    else if (FindNode<CAkMusicSwitchCntr>(Target.m_Id) != nullptr)
    {
        m_MusicSwitchId = Target.m_Id;
        m_MusicCause = Cause;
        UpdateMusic();
        m_MusicCause.m_LaunchFrame = 0; // what states choose later starts with a tick
    }
    else
    {
        capgras::NotBuilt(0x1409C31D0, "sounds that are chosen by chance or by a switch, and blends");
    }
}

void CAkAudioMgr::SetState(uint32_t GroupId, uint32_t StateId)
{
    m_States[GroupId] = StateId;
    UpdateMusic();
}

void CAkAudioMgr::SetSwitch(uint32_t, uint32_t, CAkRegisteredObj&)
{
    capgras::NotBuilt(0x1409AF890, "switches of the game's objects");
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

        const auto State = m_States.find(Level.m_GroupId);
        const uint32_t Wanted = State != m_States.end() ? State->second : 0;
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

    if (std::unique_ptr<CAkMusicRenderer> Music = Chosen != 0 ? CreateMusic(Chosen) : nullptr)
    {
        // The tracks' own volumes are in the clips.
        m_Renderer.Add(std::make_unique<CAkPBI>(*Switch, std::move(Music), 0.0f, m_MusicCause));
    }
}

void CAkAudioMgr::Handle(const MsgStopMusic& Msg)
{
    AkActionParams Params;
    Params.m_Target.m_Id = m_MusicSwitchId;
    Params.m_TransitionTime = Msg.m_Milliseconds;
    ExecuteOnSounds(Params);
    m_MusicId = 0;
}

bool CAkAudioMgr::AddPart(uint32_t SegmentId, std::vector<AkMusicPart>& Parts)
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

        const float Gain = AkDecibelsToGain(Track->GetTotalVolumeDb());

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

std::unique_ptr<CAkMusicRenderer> CAkAudioMgr::CreateMusic(uint32_t PlaylistId)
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
        if (!AddPart(Segment, Parts))
        {
            return nullptr;
        }
    }

    return std::make_unique<CAkMusicRenderer>(std::move(Parts), std::move(Order));
}
