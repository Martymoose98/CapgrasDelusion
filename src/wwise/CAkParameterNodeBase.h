#pragma once

#include <cstdint>
#include <utility>
#include <vector>

#include "wwise/AkPropBundle.h"
#include "wwise/AkRecordReader.h"
#include "wwise/CAkIndexable.h"
#include "wwise/CAkNodeModifiers.h"

class CAkAudioLibIndex;
class CAkAudioMgr;
class CAkBus;
struct AkPlayParams;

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
    FxShareSet = 16,
    FxCustom = 17,
    AuxBus = 18,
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

/** @brief Up to four buses that get a copy of the sound. */
struct AkAuxSends
{
    uint8_t m_Bits = 0;
    uint32_t m_BusIds[4] = {};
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
    const AkPositioning& GetPositioning(void) const noexcept { return m_Positioning; }

    /** @brief Volume and make-up gain of this node, of all above it and of the buses, in decibels. RTPCs and states are not in it yet. */
    float GetTotalVolumeDb(void) const noexcept;

    /** @brief This node, all above it and the buses, as they are now. Slot 42 (0x1409ED1C0, read). */
    AkSoundParams GetAudioParameters(const AkParamContext& Context) const noexcept;

    /** @brief The random parts, chosen anew for every sound, of this node and of all above it. */
    AkSoundParams ChooseRangedParameters(void) const noexcept;

    /** @brief In seconds, before the node starts at all; this node's own. 0x1409EDC20 (read). */
    float ChooseInitialDelay(const AkParamContext& Context) const noexcept;

    /** @brief Starts it, or what is below it. Slot 71. False when there was nothing to start. */
    virtual bool PlayInternal(CAkAudioMgr& Engine, const AkPlayParams& Params) = 0;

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
    AkHircType m_Type;
    CAkParameterNodeBase* m_pParent = nullptr;
    CAkBus* m_pBus = nullptr;
    bool m_bOverridesAttachment = false;
    uint8_t m_PriorityAndMidiBits = 0;
    std::vector<AkFxSlot> m_Effects;
    CAkNodeModifiers m_Modifiers;
    std::vector<AkRangedProp> m_RangedProps;
    AkPositioning m_Positioning;
    AkAuxSends m_AuxSends;
    AkAdvancedSettings m_Settings;
};

/** @brief How the sound of a bus takes back the volume of another while it is there. */
struct AkDuckInfo
{
    uint32_t m_TargetBusId;
    float m_VolumeDb;
    int32_t m_FadeOutTime; // milliseconds
    int32_t m_FadeInTime;
    uint8_t m_Curve;
    uint8_t m_TargetProp;
};

/** @brief A bus: a point where sounds are mixed and changed together. 0x14099BAD0, 0x14099B7D0 and 0x14099B6B0 (read). */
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
    uint16_t m_MaxInstances = 0;
    uint32_t m_ChannelConfig = 0;
    int32_t m_RecoveryTime = 0; // milliseconds, from the end of its sounds to the end of its ducking
    float m_MaxDuckVolumeDb = 0.0f;
    std::vector<AkDuckInfo> m_Ducks;
    std::vector<AkFxSlot> m_Effects;
};

/** @brief Where the samples of a sound are (0x1409BB5D0, read at its callers). */
struct AkBankSourceData
{
    uint32_t m_PluginId = 0; // the codec; 0x00040001 is Vorbis
    bool m_bStreamed = false;
    bool m_bIsPrefetched = false; // its first part is in the bank all the same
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
    bool PlayInternal(CAkAudioMgr& Engine, const AkPlayParams& Params) override; // 0x1409EF0F0 (read)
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

    /** @brief It only holds properties. */
    bool PlayInternal(CAkAudioMgr&, const AkPlayParams&) override { return false; }
};
