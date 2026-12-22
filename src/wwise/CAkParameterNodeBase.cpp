#include "wwise/CAkParameterNodeBase.h"

#include <algorithm>

#include "capgras/Log.h"
#include "wwise/CAkAudioLibIndex.h"
#include "wwise/CAkAudioMgr.h"

static constexpr uint32_t kMaxDepth = 64; // ours: a damaged bank could go round in a circle

static float GetVolumeDb(const AkPropBundle& Props) noexcept
{
    return Props.GetFloat(AkPropId_Volume, 0.0f) + Props.GetFloat(AkPropId_BusVolume, 0.0f) + Props.GetFloat(AkPropId_MakeUpGain, 0.0f);
}

// ---- Parts of records ------------------------------------------------------------------------------------------------------------

/** @brief A count, which are bypassed, then the slots. */
static void ReadFxSlots(AkRecordReader& Record, std::vector<AkFxSlot>& Slots)
{
    static constexpr size_t kSlotSize = 7;

    Slots.resize(Record.ReadCount<uint8_t>(kSlotSize));
    const uint8_t Bypassed = !Slots.empty() ? Record.Read<uint8_t>() : 0; // one bit each

    for (AkFxSlot& Slot : Slots)
    {
        Slot.m_Index = Record.Read<uint8_t>();
        Slot.m_FxId = Record.Read<uint32_t>();
        Slot.m_bIsShareSet = Record.Read<uint8_t>() != 0;
        Slot.m_bIsRendered = Record.Read<uint8_t>() != 0;
        Slot.m_bIsBypassed = (Bypassed >> Slot.m_Index & 1) != 0;
    }
}

/** @brief The ways that a sound can go: the points of all of them, then which belong to which, then how far chance takes them. */
static void ReadPaths(AkRecordReader& Record, AkPositioning& Positioning)
{
    static constexpr size_t kVertexSize = 3 * sizeof(float) + sizeof(int32_t);
    static constexpr size_t kPathSize = 2 * sizeof(uint32_t);
    static constexpr size_t kRangeSize = 3 * sizeof(float);

    Record.Skip(sizeof(uint8_t) + sizeof(int32_t)); // the order of several, the time between them
    Positioning.m_Path.resize(Record.ReadCount<uint32_t>(kVertexSize));

    for (AkPathVertex& Vertex : Positioning.m_Path)
    {
        Vertex.m_Position.m_X = Record.Read<float>();
        Vertex.m_Position.m_Y = Record.Read<float>();
        Vertex.m_Position.m_Z = Record.Read<float>();
        Vertex.m_Milliseconds = Record.Read<int32_t>();
    }

    const uint32_t PathCount = Record.ReadCount<uint32_t>(kPathSize + kRangeSize);
    Record.Skip(uint64_t{ PathCount } * (kPathSize + kRangeSize));

    if (PathCount > 1)
    {
        capgras::NotBuilt(0x140A069B0, "sounds that choose between several ways");
    }
}

/** @brief 0x1409D48B0 (read). */
static AkPositioning ReadPositioningParams(AkRecordReader& Record)
{
    static constexpr uint32_t kPannerShift = 2;
    static constexpr uint32_t kPathShift = 5;
    static constexpr uint8_t kTwoBits = 3;
    static constexpr uint8_t kIsAttenuated = 1 << 3;
    static constexpr uint8_t kHoldsPlace = 1 << 4; // stays where its object was at its start
    static constexpr uint8_t kLoopsPath = 1 << 6;
    static constexpr uint8_t kAroundEmitter = 1; // else around the listener

    AkPositioning Positioning;
    const uint8_t Bits = Record.Read<uint8_t>();
    Positioning.m_bIsOwn = (Bits & 1) != 0;
    Positioning.m_bIsListenerRelative = (Bits & 2) != 0;

    if (!Positioning.m_bIsOwn)
    {
        return Positioning;
    }

    Positioning.m_PannerType = static_cast<AkPannerType>(Bits >> kPannerShift & kTwoBits);
    const uint8_t PathType = Bits >> kPathShift & kTwoBits;

    if (!Positioning.m_bIsListenerRelative)
    {
        return Positioning;
    }

    const uint8_t SpaceBits = Record.Read<uint8_t>();
    Positioning.m_Spatialization = static_cast<AkSpatialization>(SpaceBits & kTwoBits);
    Positioning.m_bIsAttenuated = (SpaceBits & kIsAttenuated) != 0;
    Positioning.m_bLoopsPath = (SpaceBits & kLoopsPath) != 0;

    if (PathType == 1 || PathType == 2)
    {
        ReadPaths(Record, Positioning);
    }

    if ((SpaceBits & kHoldsPlace) != 0 || PathType > kAroundEmitter ||
        Positioning.m_Spatialization == AkSpatialization::PositionAndDirection)
    {
        capgras::NotBuilt(0x1409D71C0, "sounds that keep their place, follow the listener or have a direction");
    }

    return Positioning;
}

static AkAuxSends ReadAuxParams(AkRecordReader& Record)
{
    static constexpr uint8_t kHasSends = 1 << 3;

    AkAuxSends Sends;
    Sends.m_Bits = Record.Read<uint8_t>();

    if ((Sends.m_Bits & kHasSends) != 0)
    {
        for (uint32_t& BusId : Sends.m_BusIds)
        {
            BusId = Record.Read<uint32_t>();
        }
    }

    return Sends;
}

static constexpr uint8_t kOverridesVirtual = 1 << 4;

/** @brief 0x1409EE430 (read). */
static AkInstanceLimit MakeLimit(uint8_t Flags, uint16_t MaxInstances) noexcept
{
    static constexpr uint16_t kCountMask = 0x3FF;

    AkInstanceLimit Limit;
    Limit.m_MaxInstances = MaxInstances & kCountMask;
    Limit.m_bKillsNewest = (Flags & 1 << 0) != 0;
    Limit.m_bUsesVirtual = (Flags & 1 << 1) != 0;
    Limit.m_bIsGlobal = (Flags & 1 << 2) != 0;
    Limit.m_bIgnoresParent = (Flags & 1 << 3) != 0;

    return Limit;
}

// ---- The common part of a node ---------------------------------------------------------------------------------------------------

bool CAkParameterNodeBase::SetNodeBaseParams(AkRecordReader& Record, CAkAudioLibIndex& Index)
{
    m_bOverridesEffects = Record.Read<uint8_t>() != 0;
    ReadFxSlots(Record, m_Effects);
    m_bOverridesAttachment = (Record.Read<uint8_t>() & 1) != 0;

    if (const uint32_t BusId = Record.Read<uint32_t>())
    {
        m_pBus = Index.m_Buses.Find(BusId);

        if (m_pBus == nullptr)
        {
            return false;
        }
    }

    if (const uint32_t ParentId = Record.Read<uint32_t>())
    {
        m_pParent = Index.m_Nodes.Find(ParentId);
    }

    m_PriorityAndMidiBits = Record.Read<uint8_t>();
    m_Modifiers.m_Props.Read(Record);
    ReadRangedProps(Record, m_RangedProps);
    m_Positioning = ReadPositioningParams(Record);
    m_AuxSends = ReadAuxParams(Record);

    const uint8_t LimitFlags = Record.Read<uint8_t>();
    m_Settings.m_VirtualQueueBehavior = static_cast<AkVirtualQueueBehavior>(Record.Read<uint8_t>());
    m_Settings.m_Limit = MakeLimit(LimitFlags, Record.Read<uint16_t>());
    m_Settings.m_bOverridesVirtual = (LimitFlags & kOverridesVirtual) != 0;
    m_Settings.m_BelowThresholdBehavior = static_cast<AkBelowThresholdBehavior>(Record.Read<uint8_t>());
    m_Settings.m_HdrFlags = Record.Read<uint8_t>();

    m_Modifiers.ReadStateChunk(Record);
    m_Modifiers.ReadRtpcs(Record);

    return Record.IsFine();
}

float CAkParameterNodeBase::GetTotalVolumeDb(void) const noexcept
{
    float VolumeDb = 0.0f;
    const CAkBus* Output = nullptr;
    uint32_t Depth = 0;

    for (const CAkParameterNodeBase* Node = this; Node != nullptr && Depth < kMaxDepth; Node = Node->m_pParent, ++Depth)
    {
        VolumeDb += GetVolumeDb(Node->GetProps());
        Output = Output != nullptr ? Output : Node->m_pBus;
    }

    return VolumeDb + (Output != nullptr ? Output->GetTotalVolumeDb() : 0.0f);
}

AkSoundParams CAkParameterNodeBase::GetAudioParameters(const AkParamContext& Context) const noexcept
{
    AkSoundParams Params;
    const CAkBus* Bus = nullptr;
    uint32_t Depth = 0;

    for (const CAkParameterNodeBase* Node = this; Node != nullptr && Depth < kMaxDepth; Node = Node->m_pParent, ++Depth)
    {
        Node->m_Modifiers.AddTo(Params, Context);
        Bus = Bus != nullptr ? Bus : Node->m_pBus;
    }

    // What a bus does to its sounds one by one comes from all of them; its own volume only from those before the first one that mixes.
    for (Depth = 0; Bus != nullptr && Depth < kMaxDepth; Bus = Bus->GetParent(), ++Depth)
    {
        Bus->AddTo(Params, Context);
        Params.m_pBus = Params.m_pBus == nullptr && Bus->IsMixing() ? Bus : Params.m_pBus;

        if (Params.m_pBus == nullptr)
        {
            Bus->AddTo(Params.m_Output, Context);
        }
    }

    return Params;
}

const std::vector<AkFxSlot>& CAkParameterNodeBase::GetEffects(void) const noexcept
{
    const CAkParameterNodeBase* Node = this;

    for (uint32_t Depth = 0; Node->m_pParent != nullptr && !Node->m_bOverridesEffects && Depth < kMaxDepth; ++Depth)
    {
        Node = Node->m_pParent;
    }

    return Node->m_Effects;
}

AkSoundPlacing CAkParameterNodeBase::GetPlacing(void) const noexcept
{
    static constexpr float kPercent = 0.01f;
    static constexpr float kEverything = 100.0f;

    const CAkParameterNodeBase* Node = this;

    for (uint32_t Depth = 0; Node->m_pParent != nullptr && !Node->m_Positioning.m_bIsOwn && Depth < kMaxDepth; ++Depth)
    {
        Node = Node->m_pParent;
    }

    const AkPropBundle& Props = Node->GetProps();
    const auto GetShare = [&Props](AkPropId Id) { return std::clamp(Props.GetFloat(Id, 0.0f) * kPercent / 2.0f + 0.5f, 0.0f, 1.0f); };

    AkSoundPlacing Placing;
    Placing.m_pPositioning = &Node->m_Positioning;
    Placing.m_AttenuationId = static_cast<uint32_t>(Props.GetInt(AkPropId_AttenuationId, 0));
    Placing.m_SpaceShare = Props.GetFloat(AkPropId_SpacePercent, kEverything) * kPercent;
    Placing.m_Balance.m_Right = GetShare(AkPropId_PanLeftRight);
    Placing.m_Balance.m_Front = GetShare(AkPropId_PanFrontRear);
    Placing.m_Balance.m_Center = Props.GetFloat(AkPropId_CenterPercent, 0.0f) * kPercent;

    return Placing;
}

float CAkParameterNodeBase::GetPriority(const AkParamContext& Context, float RadiusShare) const noexcept
{
    static constexpr float kHighest = 100.0f;
    static constexpr float kDefaultOffset = -10.0f; // 0x14152EF70 (measured)
    static constexpr uint8_t kHasOwn = 1 << 0;
    static constexpr uint8_t kFollowsDistance = 1 << 1;
    const CAkParameterNodeBase* Node = this;

    for (uint32_t Depth = 0; Node->m_pParent != nullptr && (Node->m_PriorityAndMidiBits & kHasOwn) == 0 && Depth < kMaxDepth; ++Depth)
    {
        Node = Node->m_pParent;
    }

    const bool IsFollowing = (Node->m_PriorityAndMidiBits & kFollowsDistance) != 0;
    const float Offset = IsFollowing ? Node->GetProps().GetFloat(AkPropId_PriorityDistanceOffset, kDefaultOffset) : 0.0f;

    return std::clamp(Node->m_Modifiers.GetPriority(Context) + Offset * std::min(RadiusShare, 1.0f), 0.0f, kHighest);
}

const AkAdvancedSettings& CAkParameterNodeBase::GetVirtualSettings(void) const noexcept
{
    const CAkParameterNodeBase* Node = this;

    for (uint32_t Depth = 0; Node->m_pParent != nullptr && !Node->m_Settings.m_bOverridesVirtual && Depth < kMaxDepth; ++Depth)
    {
        Node = Node->m_pParent;
    }

    return Node->m_Settings;
}

AkSoundParams CAkParameterNodeBase::ChooseRangedParameters(void) const noexcept
{
    AkSoundParams Params;
    uint32_t Depth = 0;

    for (const CAkParameterNodeBase* Node = this; Node != nullptr && Depth < kMaxDepth; Node = Node->m_pParent, ++Depth)
    {
        Params.m_VolumeDb += ChooseRanged(Node->m_RangedProps, AkPropId_Volume) + ChooseRanged(Node->m_RangedProps, AkPropId_MakeUpGain);
        Params.m_PitchCents += ChooseRanged(Node->m_RangedProps, AkPropId_Pitch);
        Params.m_LowPass += ChooseRanged(Node->m_RangedProps, AkPropId_LowPass);
        Params.m_HighPass += ChooseRanged(Node->m_RangedProps, AkPropId_HighPass);
    }

    return Params;
}

float CAkParameterNodeBase::ChooseInitialDelay(const AkParamContext& Context) const noexcept
{
    return m_Modifiers.GetInitialDelay(Context) + ChooseRanged(m_RangedProps, AkPropId_InitialDelay);
}

bool CAkParameterNodeBase::IsUnder(const AkNodeRef& Target) const noexcept
{
    const CAkBus* Bus = nullptr;
    uint32_t Depth = 0;

    for (const CAkParameterNodeBase* Node = this; Node != nullptr && Depth < kMaxDepth; Node = Node->m_pParent, ++Depth)
    {
        if (!Target.m_bIsBus && Node->GetId() == Target.m_Id)
        {
            return true;
        }

        Bus = Bus != nullptr ? Bus : Node->m_pBus;
    }

    for (Depth = 0; Bus != nullptr && Depth < kMaxDepth; Bus = Bus->GetParent(), ++Depth)
    {
        if (Target.m_bIsBus && Bus->GetId() == Target.m_Id)
        {
            return true;
        }
    }

    return false;
}

// ---- The classes -----------------------------------------------------------------------------------------------------------------

bool CAkBus::SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index)
{
    static constexpr size_t kDuckSize = 18;

    if (const uint32_t ParentId = Record.Read<uint32_t>())
    {
        m_pParent = Index.m_Buses.Find(ParentId);
    }
    else
    {
        m_DeviceShareSetId = Record.Read<uint32_t>();
    }

    m_Modifiers.m_Props.Read(Record);

    ReadPositioningParams(Record);
    m_AuxSends = ReadAuxParams(Record);
    const uint8_t LimitFlags = Record.Read<uint8_t>(); // also whether it is for background music
    m_Limit = MakeLimit(LimitFlags, Record.Read<uint16_t>());
    m_Limit.m_bIsGlobal = true; // a bus knows no objects (0x14099A0A0, read)
    m_ChannelConfig = Record.Read<uint32_t>();
    Record.Skip(sizeof(uint8_t)); // its dynamic range

    m_RecoveryTime = Record.Read<int32_t>();
    m_MaxDuckVolumeDb = Record.Read<float>();
    m_Ducks.resize(Record.ReadCount<uint32_t>(kDuckSize));

    for (AkDuckInfo& Duck : m_Ducks)
    {
        Duck.m_TargetBusId = Record.Read<uint32_t>();
        Duck.m_pTarget = nullptr;
        Duck.m_VolumeDb = Record.Read<float>();
        Duck.m_FadeOutTime = Record.Read<int32_t>();
        Duck.m_FadeInTime = Record.Read<int32_t>();
        Duck.m_Curve = Record.Read<uint8_t>();
        Duck.m_TargetProp = Record.Read<uint8_t>();
    }

    ReadFxSlots(Record, m_Effects);
    Record.Skip(sizeof(uint32_t) + 2 * sizeof(uint8_t)); // an effect of the mixer, and whether the parent's attachment is left out
    m_Modifiers.ReadRtpcs(Record);
    m_Modifiers.ReadStateChunk(Record);

    return Record.IsAtEnd();
}

void CAkBus::ResolveSends(const CAkAudioLibIndex& Index)
{
    for (size_t Send = 0; Send < kSendCount; ++Send)
    {
        m_SendTargets[Send] = m_AuxSends.m_BusIds[Send] != 0 ? Index.m_Buses.Find(m_AuxSends.m_BusIds[Send]) : nullptr;
    }

    for (AkDuckInfo& Duck : m_Ducks)
    {
        Duck.m_pTarget = Index.m_Buses.Find(Duck.m_TargetBusId);
    }
}

uint32_t CAkBus::GetSpeakers(void) const noexcept
{
    // Channels in the lowest eight bits, then the kind of arrangement, then the speakers.
    static constexpr uint32_t kSpeakersShift = 12;

    return m_ChannelConfig >> kSpeakersShift;
}

bool CAkBus::IsMixing(void) const noexcept
{
    const auto IsSending = [](const CAkBus* Target) { return Target != nullptr; };

    return m_pParent == nullptr || m_bIsAuxiliary || m_ChannelConfig != 0 || !m_Effects.empty() ||
           std::any_of(m_SendTargets.begin(), m_SendTargets.end(), IsSending);
}

const CAkBus* CAkBus::FindMixingParent(void) const noexcept
{
    const CAkBus* Bus = m_pParent;

    while (Bus != nullptr && !Bus->IsMixing())
    {
        Bus = Bus->m_pParent;
    }

    return Bus;
}

AkBusOutput CAkBus::GetOutput(const AkParamContext& Context) const noexcept
{
    AkBusOutput Output;
    AddTo(Output, Context);

    for (const CAkBus* Bus = m_pParent; Bus != nullptr && !Bus->IsMixing(); Bus = Bus->m_pParent)
    {
        Bus->AddTo(Output, Context);
    }

    return Output;
}

void CAkBus::AddTo(AkSoundParams& Params, const AkParamContext& Context) const noexcept
{
    m_Modifiers.AddTo(Params, Context);
    Params.m_VolumeDb += GetDuckedVolumeDb(AkPropId_Volume, Context.m_Tick);
}

void CAkBus::AddTo(AkBusOutput& Output, const AkParamContext& Context) const noexcept
{
    m_Modifiers.AddTo(Output, Context);
    Output.m_VolumeDb += GetDuckedVolumeDb(AkPropId_BusVolume, Context.m_Tick);
}

float CAkBus::GetDuckedVolumeDb(uint8_t Prop, uint32_t Tick) const noexcept
{
    float VolumeDb = 0.0f;

    for (const auto& [Key, Fade] : m_DuckedBy)
    {
        VolumeDb += Key.second == Prop ? Fade.GetValue(Tick) : 0.0f;
    }

    return std::max(VolumeDb, m_MaxDuckVolumeDb);
}

void CAkBus::UpdateDucking(bool IsPlaying, uint32_t Tick)
{
    const DuckState OldState = m_DuckState;

    if (IsPlaying)
    {
        m_DuckState = DuckState::Ducking;
    }
    else if (m_DuckState == DuckState::Ducking)
    {
        m_DuckState = DuckState::Recovering;
        m_RecoveredTick = Tick + static_cast<uint32_t>(std::max(m_RecoveryTime, 0)) / kAkMillisecondsPerTick;
    }

    if (m_DuckState == DuckState::Recovering && static_cast<int32_t>(Tick - m_RecoveredTick) >= 0)
    {
        m_DuckState = DuckState::None;
    }

    if (m_DuckState == OldState)
    {
        return;
    }

    for (const AkDuckInfo& Duck : m_Ducks)
    {
        if (Duck.m_pTarget == nullptr)
        {
            continue;
        }

        const std::pair Key(GetId(), Duck.m_TargetProp);
        CAkTransition& Fade = Duck.m_pTarget->m_DuckedBy.try_emplace(Key, 0.0f, CAkTransition::Domain::Decibels).first->second;
        const auto Curve = static_cast<AkCurveInterpolation>(Duck.m_Curve);

        switch (m_DuckState)
        {
        case DuckState::Ducking:
            Fade.Start(Duck.m_VolumeDb, static_cast<uint32_t>(std::max(Duck.m_FadeOutTime, 0)), Curve, Tick);
            break;
        case DuckState::Recovering:
            Fade.Start(Fade.GetValue(Tick), 0, Curve, Tick); // stays where it is
            break;
        case DuckState::None:
            Fade.Start(0.0f, static_cast<uint32_t>(std::max(Duck.m_FadeInTime, 0)), Curve, Tick);
            break;
        }
    }
}

float CAkBus::GetTotalVolumeDb(void) const noexcept
{
    float VolumeDb = 0.0f;
    uint32_t Depth = 0;

    for (const CAkBus* Bus = this; Bus != nullptr && Depth < kMaxDepth; Bus = Bus->m_pParent, ++Depth)
    {
        VolumeDb += GetVolumeDb(Bus->m_Modifiers.m_Props);
    }

    return VolumeDb;
}

void AkBankSourceData::Read(AkRecordReader& Record, bool HasPluginSettings)
{
    static constexpr uint32_t kPluginKindMask = 0xF;
    static constexpr uint32_t kSourcePlugin = 2;
    static constexpr uint8_t kInBank = 0;
    static constexpr uint8_t kPrefetched = 1; // else it is only in a package

    m_PluginId = Record.Read<uint32_t>();
    const uint8_t Place = Record.Read<uint8_t>();
    m_bStreamed = Place != kInBank;
    m_bIsPrefetched = Place == kPrefetched;
    m_SourceId = Record.Read<uint32_t>();
    m_InMemorySize = Record.Read<uint32_t>();
    m_Bits = Record.Read<uint8_t>();

    if (HasPluginSettings && (m_PluginId & kPluginKindMask) == kSourcePlugin)
    {
        Record.Skip(Record.ReadCount<uint32_t>(1));
    }
}

bool CAkSound::SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index)
{
    m_Source.Read(Record, true);

    return SetNodeBaseParams(Record, Index) && Record.IsAtEnd();
}

bool CAkSound::PlayInternal(CAkAudioMgr& Engine, const AkPlayParams& Params)
{
    return Engine.PlaySound(*this, Params);
}

void CAkContainerBase::ReadChildren(AkRecordReader& Record, CAkAudioLibIndex& Index)
{
    m_Children.resize(Record.ReadCount<uint32_t>(sizeof(uint32_t)));

    for (uint32_t& ChildId : m_Children)
    {
        ChildId = Record.Read<uint32_t>();

        if (CAkParameterNodeBase* Child = Index.m_Nodes.Find(ChildId))
        {
            Child->SetParent(this);
        }
    }
}

bool CAkActorMixer::SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index)
{
    if (!SetNodeBaseParams(Record, Index))
    {
        return false;
    }

    ReadChildren(Record, Index);

    return Record.IsAtEnd();
}
