#include "wwise/CAkParameterNodeBase.h"

#include <bit>

#include "wwise/CAkAudioLibIndex.h"

// ---- Properties ----------------------------------------------------------------------------------------------------------------

void AkPropBundle::Read(AkRecordReader& Record)
{
    m_Values.resize(Record.ReadCount<uint8_t>(sizeof(uint8_t) + sizeof(uint32_t)));

    for (auto& [Id, Value] : m_Values)
    {
        Id = Record.Read<uint8_t>();
    }

    for (auto& [Id, Value] : m_Values)
    {
        Value = Record.Read<uint32_t>();
    }
}

float AkPropBundle::GetFloat(AkPropId Id, float Default) const noexcept
{
    for (const auto& [Known, Value] : m_Values)
    {
        if (Known == Id)
        {
            return std::bit_cast<float>(Value);
        }
    }

    return Default;
}

static float GetVolumeDb(const AkPropBundle& Props) noexcept
{
    return Props.GetFloat(AkPropId_Volume, 0.0f) + Props.GetFloat(AkPropId_BusVolume, 0.0f) + Props.GetFloat(AkPropId_MakeUpGain, 0.0f);
}

// ---- The common part of a node ---------------------------------------------------------------------------------------------------

bool CAkParameterNodeBase::SetNodeBaseParams(AkRecordReader& Record, CAkAudioLibIndex& Index)
{
    ReadFxChunk(Record);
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
    m_Props.Read(Record);
    m_RangedProps.resize(Record.ReadCount<uint8_t>(sizeof(uint8_t) + 2 * sizeof(uint32_t)));

    for (AkRangedProp& Prop : m_RangedProps)
    {
        Prop.m_Id = Record.Read<uint8_t>();
    }

    for (AkRangedProp& Prop : m_RangedProps)
    {
        Prop.m_Minimum = Record.Read<uint32_t>();
        Prop.m_Maximum = Record.Read<uint32_t>();
    }

    ReadPositioningParams(Record);
    ReadAuxParams(Record);

    m_Settings.m_Flags = Record.Read<uint8_t>();
    m_Settings.m_VirtualQueueBehavior = Record.Read<uint8_t>();
    m_Settings.m_MaxInstances = Record.Read<uint16_t>();
    m_Settings.m_BelowThresholdBehavior = Record.Read<uint8_t>();
    m_Settings.m_HdrFlags = Record.Read<uint8_t>();

    ReadStateChunk(Record);
    ReadRtpcs(Record);

    return Record.IsFine();
}

void CAkParameterNodeBase::ReadFxChunk(AkRecordReader& Record)
{
    static constexpr size_t kSlotSize = 7;

    Record.Skip(sizeof(uint8_t)); // whether they stand in for the parent's
    m_Effects.resize(Record.ReadCount<uint8_t>(kSlotSize));
    Record.Skip(!m_Effects.empty() ? sizeof(uint8_t) : 0); // which are bypassed

    for (AkFxSlot& Slot : m_Effects)
    {
        Slot.m_Index = Record.Read<uint8_t>();
        Slot.m_FxId = Record.Read<uint32_t>();
        Slot.m_bIsShareSet = Record.Read<uint8_t>() != 0;
        Slot.m_bIsRendered = Record.Read<uint8_t>() != 0;
    }
}

/** @brief 0x1409D48B0 (read). A path that a sound follows is passed over; nothing plays one yet. */
void CAkParameterNodeBase::ReadPositioningParams(AkRecordReader& Record)
{
    static constexpr uint32_t kPannerShift = 2;
    static constexpr uint32_t kPathShift = 5;
    static constexpr uint8_t kTwoBits = 3;
    static constexpr size_t kVertexSize = 3 * sizeof(float) + sizeof(int32_t);
    static constexpr size_t kListItemSize = 2 * sizeof(uint32_t);
    static constexpr size_t kListRangeSize = 3 * sizeof(float);

    const uint8_t Bits = Record.Read<uint8_t>();
    m_Positioning.m_bIsOwn = (Bits & 1) != 0;
    m_Positioning.m_bIsListenerRelative = (Bits & 2) != 0;

    if (!m_Positioning.m_bIsOwn)
    {
        return;
    }

    m_Positioning.m_PannerType = Bits >> kPannerShift & kTwoBits;
    m_Positioning.m_PathType = Bits >> kPathShift & kTwoBits;

    if (!m_Positioning.m_bIsListenerRelative)
    {
        return;
    }

    m_Positioning.m_Bits3d = Record.Read<uint8_t>();

    if (m_Positioning.m_PathType == 1 || m_Positioning.m_PathType == 2)
    {
        Record.Skip(sizeof(uint8_t) + sizeof(int32_t)); // the order of the paths, the time between them
        Record.Skip(uint64_t{ Record.ReadCount<uint32_t>(kVertexSize) } * kVertexSize);
        Record.Skip(uint64_t{ Record.ReadCount<uint32_t>(kListItemSize + kListRangeSize) } * (kListItemSize + kListRangeSize));
    }
}

void CAkParameterNodeBase::ReadAuxParams(AkRecordReader& Record)
{
    static constexpr uint8_t kHasSends = 1 << 3;

    m_AuxBits = Record.Read<uint8_t>();

    if ((m_AuxBits & kHasSends) != 0)
    {
        for (uint32_t& BusId : m_AuxBusIds)
        {
            BusId = Record.Read<uint32_t>();
        }
    }
}

void CAkParameterNodeBase::ReadStateChunk(AkRecordReader& Record)
{
    static constexpr size_t kPropertySize = 3;

    for (uint32_t Left = Record.CheckCount(Record.ReadVariable(), kPropertySize); Left > 0; --Left)
    {
        Record.ReadVariable(); // a property that states change
        Record.Skip(2 * sizeof(uint8_t));
    }

    m_StateGroups.resize(Record.CheckCount(Record.ReadVariable(), sizeof(uint32_t) + 2 * sizeof(uint8_t)));

    for (AkStateGroupChunk& Group : m_StateGroups)
    {
        Group.m_GroupId = Record.Read<uint32_t>();
        Group.m_SyncType = Record.Read<uint8_t>();
        Group.m_States.resize(Record.CheckCount(Record.ReadVariable(), 2 * sizeof(uint32_t)));

        for (auto& [StateId, InstanceId] : Group.m_States)
        {
            StateId = Record.Read<uint32_t>();
            InstanceId = Record.Read<uint32_t>();
        }
    }
}

void CAkParameterNodeBase::ReadRtpcs(AkRecordReader& Record)
{
    static constexpr size_t kMinSize = 14;

    m_Rtpcs.resize(Record.ReadCount<uint16_t>(kMinSize));

    for (AkRtpcSubscription& Curve : m_Rtpcs)
    {
        Curve.m_RtpcId = Record.Read<uint32_t>();
        Curve.m_Type = Record.Read<uint8_t>();
        Curve.m_Accumulation = Record.Read<uint8_t>();
        Curve.m_ParamId = Record.ReadVariable();
        Curve.m_CurveId = Record.Read<uint32_t>();
        Curve.m_Scaling = Record.Read<uint8_t>();
        Curve.m_Points.resize(Record.ReadCount<uint16_t>(sizeof(AkRtpcPoint)));

        for (AkRtpcPoint& Point : Curve.m_Points)
        {
            Point = Record.Read<AkRtpcPoint>();
        }
    }
}

float CAkParameterNodeBase::GetTotalVolumeDb(void) const noexcept
{
    static constexpr uint32_t kMaxDepth = 64; // ours: a damaged bank could go round in a circle

    float VolumeDb = 0.0f;
    const CAkBus* Output = nullptr;
    uint32_t Depth = 0;

    for (const CAkParameterNodeBase* Node = this; Node != nullptr && Depth < kMaxDepth; Node = Node->m_pParent, ++Depth)
    {
        VolumeDb += GetVolumeDb(Node->m_Props);
        Output = Output != nullptr ? Output : Node->m_pBus;
    }

    return VolumeDb + (Output != nullptr ? Output->GetTotalVolumeDb() : 0.0f);
}

// ---- The classes -----------------------------------------------------------------------------------------------------------------

bool CAkBus::SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index)
{
    if (const uint32_t ParentId = Record.Read<uint32_t>())
    {
        m_pParent = Index.m_Buses.Find(ParentId);
    }
    else
    {
        m_DeviceShareSetId = Record.Read<uint32_t>();
    }

    m_Props.Read(Record);

    return Record.IsFine();
}

float CAkBus::GetTotalVolumeDb(void) const noexcept
{
    static constexpr uint32_t kMaxDepth = 64;

    float VolumeDb = 0.0f;
    uint32_t Depth = 0;

    for (const CAkBus* Bus = this; Bus != nullptr && Depth < kMaxDepth; Bus = Bus->m_pParent, ++Depth)
    {
        VolumeDb += GetVolumeDb(Bus->m_Props);
    }

    return VolumeDb;
}

void AkBankSourceData::Read(AkRecordReader& Record, bool HasPluginSettings)
{
    static constexpr uint32_t kPluginKindMask = 0xF;
    static constexpr uint32_t kSourcePlugin = 2;

    m_PluginId = Record.Read<uint32_t>();
    m_bStreamed = Record.Read<uint8_t>() != 0;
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

bool CAkUnbuiltContainer::SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index)
{
    return SetNodeBaseParams(Record, Index);
}
