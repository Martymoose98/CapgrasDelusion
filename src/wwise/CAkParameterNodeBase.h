#pragma once

#include <cstdint>
#include <utility>
#include <vector>

#include "wwise/AkPropBundle.h"
#include "wwise/AkRecordReader.h"
#include "wwise/CAkIndexable.h"
#include "wwise/CAkNodeModifiers.h"

class CAkAudioLibIndex;
class CAkBus;

/** @brief The kinds of objects in a bank's HIRC part, as the loader tells them apart (0x1409BCC90, read). The names are Wwise's. */
enum class AkHircType : uint8_t
{
    State = 1,
    Sound = 2,
    Action = 3,
    Event = 4,
    RanSeqCntr = 5,
    SwitchCntr = 6,
    ActorMixer = 7,
    Bus = 8,
    LayerCntr = 9,
    MusicSegment = 10,
    MusicTrack = 11,
    MusicSwitchCntr = 12,
    MusicRanSeqCntr = 13,
    AuxBus = 18,
};

/** @brief A curve point of an RTPC: from a game value to a property. */
struct AkRtpcPoint
{
    float m_From;
    float m_To;
    uint32_t m_Interpolation;
};

/** @brief A property that follows a value of the game. */
struct AkRtpcSubscription
{
    uint32_t m_RtpcId;
    uint8_t m_Type;
    uint8_t m_Accumulation;
    uint32_t m_ParamId;
    uint32_t m_CurveId;
    uint8_t m_Scaling;
    std::vector<AkRtpcPoint> m_Points;
};

/** @brief A group of states that a node follows, and the properties it has in each. */
struct AkStateGroupChunk
{
    uint32_t m_GroupId;
    uint8_t m_SyncType;
    std::vector<std::pair<uint32_t, uint32_t>> m_States; // a state, and the object with its properties
};

struct AkFxSlot
{
    uint8_t m_Index;
    uint32_t m_FxId;
    bool m_bIsShareSet;
    bool m_bIsRendered;
};

/** @brief How a node stands in space (0x1409D48B0, read). */
struct AkPositioning
{
    bool m_bIsOwn = false; // else the parent's
    bool m_bIsListenerRelative = false;
    uint8_t m_PannerType = 0;
    uint8_t m_PathType = 0; // 0: the emitter's own place
    uint8_t m_Bits3d = 0;
};

/** @brief How many instances of a node there may be, and what becomes of those that are too many or too quiet. */
struct AkAdvancedSettings
{
    uint8_t m_Flags = 0;
    uint8_t m_VirtualQueueBehavior = 0;
    uint16_t m_MaxInstances = 0; // 0: any number
    uint8_t m_BelowThresholdBehavior = 0;
    uint8_t m_HdrFlags = 0;
};

/** @brief What actions have changed about a volume, along the whole way up. */
struct AkModifiedVolume
{
    float m_OffsetDb = 0.0f;
    float m_MuteRatio = 1.0f;
};

/**
 * @brief A node of the sound hierarchy: everything between a bus and a sound. After Wwise's class of that name; this is its state as
 * the bank sets it, and not yet what runs on it.
 */
class CAkParameterNodeBase : public CAkIndexable
{
public:
    CAkParameterNodeBase(uint32_t Id, AkHircType Type) noexcept : CAkIndexable(Id), m_Type(Type) {}

    AkHircType GetType(void) const noexcept { return m_Type; }

    /** @brief Reads the whole record behind the number. Each class starts with its own part, or with SetNodeBaseParams. */
    virtual bool SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index) = 0;

    CAkParameterNodeBase* GetParent(void) const noexcept { return m_pParent; }
    void SetParent(CAkParameterNodeBase* Parent) noexcept { m_pParent = Parent; }
    CAkBus* GetOverrideBus(void) const noexcept { return m_pBus; }
    const AkPropBundle& GetProps(void) const noexcept { return m_Modifiers.m_Props; }

    /** @brief What actions change while the game runs. */
    CAkNodeModifiers& GetModifiers(void) noexcept { return m_Modifiers; }
    const std::vector<AkRtpcSubscription>& GetRtpcs(void) const noexcept { return m_Rtpcs; }
    const std::vector<AkStateGroupChunk>& GetStateGroups(void) const noexcept { return m_StateGroups; }
    const AkPositioning& GetPositioning(void) const noexcept { return m_Positioning; }

    /** @brief Volume and make-up gain of this node, of all above it and of the buses, in decibels. RTPCs and states are not in it yet. */
    float GetTotalVolumeDb(void) const noexcept;

    /** @brief What actions have changed on this node, all above it and the buses, for the object. */
    AkModifiedVolume GetModifiedVolume(AkGameObjectId ObjectId, uint32_t Tick) const noexcept;

    /**
     * @brief True for the target itself and for what is below it. The way goes up the parents, and from the first bus that is met up the
     * buses (0x140993ED0, read).
     */
    bool IsUnder(const AkNodeRef& Target) const noexcept;

protected:
    /**
     * @brief The part that every node has, in the order of 0x1409D4490 (read): effects, bus, parent, priority and MIDI bits, properties,
     * positioning, sends, settings, states, RTPCs. A bus that is missing is an error, a parent that is missing is not: it comes later and
     * names its children.
     */
    bool SetNodeBaseParams(AkRecordReader& Record, CAkAudioLibIndex& Index);

private:
    void ReadFxChunk(AkRecordReader& Record);
    void ReadPositioningParams(AkRecordReader& Record);
    void ReadAuxParams(AkRecordReader& Record);
    void ReadStateChunk(AkRecordReader& Record);
    void ReadRtpcs(AkRecordReader& Record);

    static constexpr size_t kAuxSendCount = 4;

    AkHircType m_Type;
    CAkParameterNodeBase* m_pParent = nullptr;
    CAkBus* m_pBus = nullptr;
    bool m_bOverridesAttachment = false;
    uint8_t m_PriorityAndMidiBits = 0;
    std::vector<AkFxSlot> m_Effects;
    CAkNodeModifiers m_Modifiers;
    std::vector<AkRangedProp> m_RangedProps;
    AkPositioning m_Positioning;
    uint8_t m_AuxBits = 0;
    uint32_t m_AuxBusIds[kAuxSendCount] = {};
    AkAdvancedSettings m_Settings;
    std::vector<AkStateGroupChunk> m_StateGroups;
    std::vector<AkRtpcSubscription> m_Rtpcs;
};

/** @brief A bus. Only its parent and its volume are read so far. */
class CAkBus final : public CAkIndexable
{
public:
    using CAkIndexable::CAkIndexable;

    bool SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index);
    float GetTotalVolumeDb(void) const noexcept;
    const CAkBus* GetParent(void) const noexcept { return m_pParent; }
    CAkNodeModifiers& GetModifiers(void) noexcept { return m_Modifiers; }
    const CAkNodeModifiers& GetModifiers(void) const noexcept { return m_Modifiers; }

private:
    CAkBus* m_pParent = nullptr;
    uint32_t m_DeviceShareSetId = 0; // of the highest bus: its output
    CAkNodeModifiers m_Modifiers;
};

/** @brief Where the samples of a sound are (0x1409BB5D0, read at its callers). */
struct AkBankSourceData
{
    uint32_t m_PluginId = 0; // the codec; 0x00040001 is Vorbis
    bool m_bStreamed = false;
    uint32_t m_SourceId = 0;
    uint32_t m_InMemorySize = 0;
    uint8_t m_Bits = 0;

    /** @brief Also passes over the settings of a source that makes its sound itself. */
    void Read(AkRecordReader& Record, bool HasPluginSettings);
};

/** @brief 0x1409EF340 (read). */
class CAkSound final : public CAkParameterNodeBase
{
public:
    explicit CAkSound(uint32_t Id) noexcept : CAkParameterNodeBase(Id, AkHircType::Sound) {}

    bool SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index) override;
    const AkBankSourceData& GetSource(void) const noexcept { return m_Source; }

private:
    AkBankSourceData m_Source;
};

/** @brief A node with others below it. */
class CAkContainerBase : public CAkParameterNodeBase
{
public:
    using CAkParameterNodeBase::CAkParameterNodeBase;

    const std::vector<uint32_t>& GetChildren(void) const noexcept { return m_Children; }

protected:
    /** @brief A count and the numbers. Children that are there already learn who their parent is (0x140A08DA0, read). */
    void ReadChildren(AkRecordReader& Record, CAkAudioLibIndex& Index);

private:
    std::vector<uint32_t> m_Children;
};

/** @brief 0x140A08DA0 (read). */
class CAkActorMixer final : public CAkContainerBase
{
public:
    explicit CAkActorMixer(uint32_t Id) noexcept : CAkContainerBase(Id, AkHircType::ActorMixer) {}

    bool SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index) override;
};

/**
 * @brief A random, sequence, switch or blend container: the common part is read, its own part is kept as bytes until it is built
 * (0x1409C31D0, 0x140A0B0C0, 0x140A0D440).
 */
class CAkUnbuiltContainer final : public CAkParameterNodeBase
{
public:
    using CAkParameterNodeBase::CAkParameterNodeBase;

    bool SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index) override;
};
