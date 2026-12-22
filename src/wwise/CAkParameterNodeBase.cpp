#include "wwise/CAkParameterNodeBase.h"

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
    Record.Skip(!Slots.empty() ? sizeof(uint8_t) : 0);

    for (AkFxSlot& Slot : Slots)
    {
        Slot.m_Index = Record.Read<uint8_t>();
        Slot.m_FxId = Record.Read<uint32_t>();
        Slot.m_bIsShareSet = Record.Read<uint8_t>() != 0;
        Slot.m_bIsRendered = Record.Read<uint8_t>() != 0;
    }
}

/** @brief 0x1409D48B0 (read). A path that a sound follows is passed over; nothing plays one yet. */
static AkPositioning ReadPositioningParams(AkRecordReader& Record)
{
    static constexpr uint32_t kPannerShift = 2;
    static constexpr uint32_t kPathShift = 5;
    static constexpr uint8_t kTwoBits = 3;
    static constexpr size_t kVertexSize = 3 * sizeof(float) + sizeof(int32_t);
    static constexpr size_t kListItemSize = 2 * sizeof(uint32_t);
    static constexpr size_t kListRangeSize = 3 * sizeof(float);

    AkPositioning Positioning;
    const uint8_t Bits = Record.Read<uint8_t>();
    Positioning.m_bIsOwn = (Bits & 1) != 0;
    Positioning.m_bIsListenerRelative = (Bits & 2) != 0;

    if (!Positioning.m_bIsOwn)
    {
        return Positioning;
    }

    Positioning.m_PannerType = Bits >> kPannerShift & kTwoBits;
    Positioning.m_PathType = Bits >> kPathShift & kTwoBits;

    if (!Positioning.m_bIsListenerRelative)
    {
        return Positioning;
    }

    Positioning.m_Bits3d = Record.Read<uint8_t>();

    if (Positioning.m_PathType == 1 || Positioning.m_PathType == 2)
    {
        Record.Skip(sizeof(uint8_t) + sizeof(int32_t)); // the order of the paths, the time between them
        Record.Skip(uint64_t{ Record.ReadCount<uint32_t>(kVertexSize) } * kVertexSize);
        Record.Skip(uint64_t{ Record.ReadCount<uint32_t>(kListItemSize + kListRangeSize) } * (kListItemSize + kListRangeSize));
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

// ---- The common part of a node ---------------------------------------------------------------------------------------------------

bool CAkParameterNodeBase::SetNodeBaseParams(AkRecordReader& Record, CAkAudioLibIndex& Index)
{
    Record.Skip(sizeof(uint8_t)); // whether the effects stand in for the parent's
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

    m_Settings.m_Flags = Record.Read<uint8_t>();
    m_Settings.m_VirtualQueueBehavior = Record.Read<uint8_t>();
    m_Settings.m_MaxInstances = Record.Read<uint16_t>();
    m_Settings.m_BelowThresholdBehavior = Record.Read<uint8_t>();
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

    for (Depth = 0; Bus != nullptr && Depth < kMaxDepth; Bus = Bus->GetParent(), ++Depth)
    {
        Bus->GetModifiers().AddTo(Params, Context);
    }

    return Params;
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
    ReadAuxParams(Record);
    Record.Skip(sizeof(uint8_t)); // what becomes of the oldest sound when there are too many, and whether it is for background music
    m_MaxInstances = Record.Read<uint16_t>();
    m_ChannelConfig = Record.Read<uint32_t>();
    Record.Skip(sizeof(uint8_t)); // its dynamic range

    m_RecoveryTime = Record.Read<int32_t>();
    m_MaxDuckVolumeDb = Record.Read<float>();
    m_Ducks.resize(Record.ReadCount<uint32_t>(kDuckSize));

    for (AkDuckInfo& Duck : m_Ducks)
    {
        Duck.m_TargetBusId = Record.Read<uint32_t>();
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

    if (!m_Ducks.empty())
    {
        capgras::NotBuilt(0x14099BAD0, "a bus that takes back the volume of another");
    }

    if (!m_Effects.empty())
    {
        capgras::NotBuilt(0x14099B6B0, "effects on buses");
    }

    return Record.IsAtEnd();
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
