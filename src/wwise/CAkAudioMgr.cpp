#include "wwise/CAkAudioMgr.h"

#include <algorithm>
#include <cmath>

#include <Windows.h>
#include <xmmintrin.h>

#include "capgras/Log.h"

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
    m_Music.Clear();
    m_Renderer.Clear();
    m_Modulators.Clear();
    m_LEngine.Clear();
}

bool CAkAudioMgr::Load(void)
{
    if (!m_Codebooks.Load(m_Settings.m_ProgramPath) || !m_Banks.OpenPackages(m_Settings.m_SoundFolder, m_Settings.m_Language) ||
        !m_Banks.LoadAllBanks())
    {
        return false;
    }

    m_Patterns.Load(m_Settings.m_ProgramPath); // without them RoomVerb only has no early reflections

    capgras::Log("sound: %zu banks, %zu events, %zu actions, %zu nodes, %zu buses", m_Banks.GetBankCount(), m_Index.m_Events.GetCount(),
                 m_Index.m_Actions.GetCount(), m_Index.m_Nodes.GetCount(), m_Index.m_Buses.GetCount());

    const auto NoteDucks = [this](CAkBus& Bus)
    {
        if (Bus.HasDucks())
        {
            m_DuckingBuses.push_back(&Bus);
        }
    };

    m_Index.m_Buses.ForEach(NoteDucks);

    return true;
}

std::unique_ptr<CAkEffect> CAkAudioMgr::CreateEffect(const AkFxSlot& Slot)
{
    const CAkFxBase* Fx = (Slot.m_bIsShareSet ? m_Index.m_ShareSets : m_Index.m_CustomFx).Find(Slot.m_FxId);

    return Fx != nullptr && !Slot.m_bIsRendered ? Fx->CreateEffect({ m_RTPCMgr, m_Patterns, m_Tick }) : nullptr;
}

CAkPBI& CAkAudioMgr::StartSound(const CAkParameterNodeBase& Node, std::unique_ptr<CAkVPLSrc> Source, const AkPlayParams& Params)
{
    CAkPBI& Playing = m_Renderer.Add(std::make_unique<CAkPBI>(Node, std::move(Source), Node.ChooseRangedParameters(), Params));
    std::vector<std::unique_ptr<CAkEffect>> Effects;

    for (const AkFxSlot& Slot : Node.GetEffects())
    {
        if (std::unique_ptr<CAkEffect> Effect = !Slot.m_bIsBypassed ? CreateEffect(Slot) : nullptr)
        {
            Effects.push_back(std::move(Effect));
        }
    }

    Playing.SetAttenuation(m_Index.m_Attenuations.Find(Node.GetPlacing().m_AttenuationId));
    Playing.SetEffects(std::move(Effects));
    Playing.SetNumber(++m_SoundCount);

    const std::optional<CAkPlayingMgr::Entry> Event = m_PlayingMgr.Find(Playing.GetPlayingId());
    Playing.SetPositionWanted(Event && (Event->m_Flags & AkCallback_EnableGetSourcePlayPosition) != 0);

    return Playing;
}

void CAkAudioMgr::Run(void)
{
    SetThreadDescription(GetCurrentThread(), L"AK::EventManager");
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL); // 0x1409A8FB0 (read)

    // Ours: what dies away in a reverb must not end in numbers so small that they cost the processor a hundred times as much.
    _MM_SET_FLUSH_ZERO_MODE(_MM_FLUSH_ZERO_ON);

    Load(); // without banks the game goes on in silence; every event ends at once
    m_Media.StartThread();

    if (!m_Settings.m_OutputFile.empty())
    {
        m_FileSink.Start(m_Settings.m_OutputFile) ? Play(m_FileSink) : PlaySilently();
    }
    else
    {
        m_Sink.Start() ? Play(m_Sink) : PlaySilently();
    }
}

template <typename T>
void CAkAudioMgr::Play(T& Sink)
{
    std::vector<float> Samples(size_t{ kAkFramesPerTick } * kAkOutputChannels);

    while (!m_bIsEnding)
    {
        if (Sink.WaitForRoom(kAkMillisecondsPerTick))
        {
            Perform(Samples.data());
            Sink.Submit(Samples);
        }
    }
}

void CAkAudioMgr::PlaySilently(void)
{
    std::vector<float> Samples(size_t{ kAkFramesPerTick } * kAkOutputChannels);

    while (!m_bIsEnding)
    {
        Sleep(kAkMillisecondsPerTick);
        Perform(Samples.data());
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
    const CAkPositionRepository::Clock::time_point Now = CAkPositionRepository::Clock::now();

    ProcessMsgQueue();

    if (m_RTPCMgr.HasBuiltIns())
    {
        m_Registry.ForEach([this](const CAkRegisteredObj& Object) { UpdatePlace(Object); });
    }

    ProcessPending();
    m_FadeTick = m_Tick + 1;
    m_Music.PerformNextFrame();

    for (const std::unique_ptr<CAkPBI>& Sound : m_Renderer.GetSounds())
    {
        Sound->WantModulators();
    }

    const CAkListener Listener = GetListener();

    m_Modulators.Move();
    m_Renderer.UpdatePriorities(m_Tick, m_RTPCMgr, Listener);
    m_Renderer.UpdateVirtual();

    for (CAkBus* Bus : m_DuckingBuses)
    {
        Bus->UpdateDucking(m_Renderer.IsPlayingIn(*Bus), m_Tick);
    }

    const std::vector<std::unique_ptr<CAkPBI>> Ended = m_Renderer.Render(m_LEngine, m_FadeTick, m_RTPCMgr, Listener);
    m_LEngine.Perform(Output, { m_RTPCMgr, kAkInvalidGameObject, m_FadeTick });

    for (const std::unique_ptr<CAkPBI>& Sound : m_Renderer.GetSounds())
    {
        if (Sound->TakeBegin())
        {
            m_PlayingMgr.SetDuration(Sound->GetPlayingId(), Sound->GetDuration());
            PrepareCrossFade(*Sound);
        }

        if (const std::optional<AkSourcePosition> Position = Sound->GetSourcePosition())
        {
            m_Positions.UpdatePositionInfo(Sound->GetPlayingId(), Sound->GetNumber(), *Position, Now);
        }
    }

    ++m_Tick;

    for (const std::unique_ptr<CAkPBI>& Sound : Ended)
    {
        // What comes next is started first, so that the event is not over in between.
        if (Sound->GetContinuation() && !Sound->HasFadedOut(m_Tick))
        {
            const CAkTransition& Fade = Sound->GetPlayStopFade();
            Sound->GetContinuation()->Release(*this, Fade.IsRunning(m_Tick) ? &Fade : nullptr);
        }

        m_Positions.RemoveSource(Sound->GetNumber());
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

    if (Object)
    {
        UpdatePlace(*Object); // a delay can follow the distance (0x14098F6D0, read)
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

    // What the engine starts itself is begun a step ahead, so that its file can be there in time.
    static constexpr uint32_t kLookAhead = 1; // ticks; the default of retail's settings, which the game keeps (0x140974010, read)

    const uint64_t DelayFrames = Pending.m_pAction->GetDelayFrames() + ExtraFrames;
    const auto WholeTicks = static_cast<uint32_t>(DelayFrames / kAkFramesPerTick);
    const uint32_t DelayTicks = WholeTicks - (Pending.m_pOwnAction ? std::min(WholeTicks, kLookAhead) : 0);
    Pending.m_LaunchTick = m_Tick + DelayTicks;
    Pending.m_LaunchFrame = static_cast<uint32_t>(DelayFrames - uint64_t{ DelayTicks } * kAkFramesPerTick);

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

/** @brief An action that the engine has made itself, for the one that Params come from. */
static AkPendingAction MakePlayAction(std::shared_ptr<CAkActionPlayAndContinue> Action, const AkPlayParams& Params)
{
    AkPendingAction Pending = Params.m_Cause;
    Pending.m_pOwnAction = std::move(Action);
    Pending.m_pAction = Pending.m_pOwnAction.get();
    Pending.m_PauseCount = 0;

    return Pending;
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
    const auto DelayFrames = static_cast<uint64_t>(std::llround(double{ Delay } * kAkSampleRate));

    return PlayNodeLater(Target, Params, DelayFrames + Params.m_Cause.m_LaunchFrame, true);
}

bool CAkAudioMgr::PlayNodeLater(const AkNodeRef& Target, const AkPlayParams& Params, uint64_t DelayFrames, bool IsOwnDelay)
{
    if (Params.m_Continuation)
    {
        Params.m_Continuation->AddUser();
    }

    EnqueueAction(MakePlayAction(std::make_shared<CAkActionPlayAndContinue>(Target, Params, IsOwnDelay), Params), DelayFrames);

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

    const AkSoundPlacing Placing = Sound.GetPlacing();
    const CAkAttenuation* Attenuation = m_Index.m_Attenuations.Find(Placing.m_AttenuationId);
    const float RadiusShare = AkGetRadiusShare(Placing, Attenuation, Params.m_Cause.m_pObject.get(), GetListener());
    const float Priority = Sound.GetPriority({ m_RTPCMgr, Params.m_Cause.GetObjectId(), m_Tick }, RadiusShare);
    const CAkURenderer::Admission Admitted = m_Renderer.Admit(Sound, Params.m_Cause.m_pObject.get(), Priority, m_Tick);

    if (Admitted == CAkURenderer::Admission::Reject)
    {
        return false;
    }

    const AkBankSourceData& Data = Sound.GetSource();
    std::shared_ptr<const AkMedia> Media;

    if ((Data.m_PluginId & kPluginKindMask) == kSourcePlugin)
    {
        const CAkFxBase* Fx = m_Index.m_CustomFx.Find(Data.m_SourceId);
        Media = Fx != nullptr ? Fx->CreateSource(m_RTPCMgr, m_Tick) : nullptr;
    }
    else
    {
        Media = m_Media.Get(Data);
    }

    auto Source = std::make_unique<CAkFileSource>(std::move(Media), Sound.GetProps().GetInt(AkPropId_Loop, 1));
    CAkPBI& Playing = StartSound(Sound, std::move(Source), Params);
    Playing.SetPriority(Priority);
    Playing.SetVirtual(Admitted == CAkURenderer::Admission::PlayVirtual);
    Playing.FadeIn(Params.m_FadeTime, Params.m_FadeCurve, m_Tick);
    StartModulators(Playing, Params);

    if (Params.m_Continuation)
    {
        Params.m_Continuation->AddUser();
    }

    return true;
}

void CAkAudioMgr::StartModulators(CAkPBI& Sound, const AkPlayParams& Params)
{
    CAkModulatorMgr::Trigger Cause;
    Cause.m_ObjectId = Params.m_Cause.GetObjectId();
    Cause.m_PlayingId = Params.m_Cause.m_PlayingId;
    Cause.m_SoundNumber = Sound.GetNumber();
    Cause.m_bIsFirst = Params.m_bStartsModulators;
    Cause.m_StartFrame = Params.m_Cause.m_LaunchFrame;
    AkSoundModulation Modulation;

    for (const CAkParameterNodeBase* Node = &Sound.GetNode(); Node != nullptr; Node = Node->GetParent())
    {
        for (const AkRtpcSubscription& Curve : Node->GetModifiers().GetRtpcs())
        {
            const bool IsMoved = Curve.m_Type == AkRtpcSubscription::kModulator;
            const CAkModulator* Modulator = IsMoved ? m_Index.m_Modulators.Find(Curve.m_RtpcId) : nullptr;
            const std::shared_ptr<CAkModulatorCtx> Ctx = Modulator != nullptr ? m_Modulators.Start(*Modulator, Cause) : nullptr;

            if (!Ctx)
            {
                continue;
            }

            Modulation.Add(Curve.m_RtpcId, Ctx);

            if (Curve.m_bIsGain)
            {
                Modulation.AddGain(Ctx, Curve);
            }
        }
    }

    Sound.SetModulation(std::move(Modulation));
}

void CAkAudioMgr::PrepareCrossFade(CAkPBI& Sound)
{
    static constexpr float kMinDuration = 50.0f;        // milliseconds
    static constexpr float kMaxShareOfDuration = 0.5f;

    const float Duration = Sound.GetContinuation() && !Sound.WasStopped() ? Sound.GetDuration() : 0.0f;

    if (Duration < kMinDuration)
    {
        return;
    }

    const std::optional<CAkContinuation::Next> Next = CAkContinuation::TakeCrossFade(Sound.GetContinuation());

    if (!Next)
    {
        return;
    }

    const bool KeepsPower = Next->m_pContainer->GetTransition() == CAkRanSeqCntr::Transition::CrossFadePower;
    const float FadeTime = std::min(Duration * kMaxShareOfDuration, Next->m_pContainer->GetTransitionTime());

    auto Action = std::make_shared<CAkActionPlayAndContinue>(AkNodeRef{ Next->m_NodeId, false }, Next->m_Params, false);
    Action->SetCrossFade(Sound.GetNumber(), static_cast<uint32_t>(FadeTime),
                         KeepsPower ? AkCurveInterpolation::Sine : AkCurveInterpolation::Linear);
    Sound.DropContinuation();

    EnqueueAction(MakePlayAction(std::move(Action), Next->m_Params), AkMillisecondsToFrames(Duration - FadeTime));
}

bool CAkAudioMgr::StopSound(uint64_t Number, uint32_t Milliseconds, AkCurveInterpolation Curve)
{
    CAkPBI* Sound = m_Renderer.Find(Number);

    if (Sound == nullptr)
    {
        return false;
    }

    Sound->Stop(Milliseconds, Curve, m_Tick);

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

    m_Music.SetGroup(true, GroupId, StateId, kAkInvalidGameObject);
}

void CAkAudioMgr::Handle(const MsgSwitch& Msg)
{
    m_SwitchMgr.SetSwitch(Msg.m_GroupId, Msg.m_ObjectId, Msg.m_SwitchId);
    m_Music.SetGroup(false, Msg.m_GroupId, Msg.m_SwitchId, Msg.m_ObjectId);
}

void CAkAudioMgr::ExecuteOnSounds(const AkActionParams& Params)
{
    m_Renderer.Execute(Params, m_Tick);
    m_Music.Execute(Params);
}

CAkListener CAkAudioMgr::GetListener(void) const
{
    const std::shared_ptr<CAkRegisteredObj> Object = m_Registry.Find(m_ListenerId);

    return Object ? CAkListener(Object->GetTransform()) : CAkListener();
}

void CAkAudioMgr::UpdatePlace(const CAkRegisteredObj& Object)
{
    if (m_RTPCMgr.HasBuiltIns())
    {
        m_RTPCMgr.SetPlace(Object.GetId(), GetListener().GetPlace(Object.GetTransform().m_Position), m_Tick);
    }
}

void CAkAudioMgr::Handle(const MsgPosition& Msg)
{
    if (const std::shared_ptr<CAkRegisteredObj> Object = m_Registry.Find(Msg.m_ObjectId))
    {
        Object->SetTransform(Msg.m_Transform);
    }
}

void CAkAudioMgr::Handle(const MsgPitch& Msg)
{
    if (const std::shared_ptr<CAkRegisteredObj> Object = m_Registry.Find(Msg.m_ObjectId))
    {
        Object->SetPitchCents(Msg.m_Cents);
    }
}

void CAkAudioMgr::Handle(const MsgUnregister& Msg)
{
    m_RTPCMgr.RemoveObject(Msg.m_ObjectId);
    m_Registry.UnregisterObject(Msg.m_ObjectId);
    m_SwitchMgr.RemoveObject(Msg.m_ObjectId);
}

void CAkAudioMgr::Handle(const MsgRTPC& Msg)
{
    m_RTPCMgr.SetValue(Msg.m_ValueId, Msg.m_ObjectId, AkValueMeaning::Independent, Msg.m_Value, Msg.m_Milliseconds, Msg.m_Curve, m_Tick);
}

// ---- For the music ---------------------------------------------------------------------------------------------------------------

uint32_t CAkAudioMgr::GetGroupValue(bool IsState, uint32_t GroupId, AkGameObjectId ObjectId) const
{
    return IsState ? m_StateMgr.GetState(GroupId) : m_SwitchMgr.GetSwitch(GroupId, ObjectId);
}

/** @brief 0x140A2D840 (read): every piece of a file is a sound of its own, on its track. */
void CAkAudioMgr::PlayClip(const AkMusicClipStart& Start, const AkPlayParams& Params)
{
    auto Source = std::make_unique<CAkMusicSource>(Start.m_Media, Start.m_SourceStart, Start.m_bRepeats, Start.m_Sound);
    AkPlayParams Own = Params;
    Own.m_Continuation.reset();

    StartSound(Start.m_Track, std::move(Source), Own).SetMusicSound(Start.m_Sound, Start.m_Delay);
}
