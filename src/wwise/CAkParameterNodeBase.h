#pragma once

#include <array>
#include <map>
#include <cstdint>
#include <utility>
#include <vector>

#include "wwise/AkPropBundle.h"
#include "wwise/AkRecordReader.h"
#include "wwise/AkSpeakerPan.h"
#include "wwise/CAkIndexable.h"
#include "wwise/CAkNodeModifiers.h"
#include "wwise/CAkPath.h"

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
    Attenuation = 14,
    FxShareSet = 16,
    FxCustom = 17,
    AuxBus = 18,
    LfoModulator = 19,
    EnvelopeModulator = 20,
    AudioDevice = 21,
    TimeModulator = 22,
};

struct AkFxSlot
{
    uint8_t m_Index;
    uint32_t m_FxId;
    bool m_bIsShareSet;
    bool m_bIsRendered;
    bool m_bIsBypassed;
};

/** @brief How the channels of a sound that is not in space find their speakers. */
enum class AkPannerType : uint8_t
{
    Speakers = 0, // each its own
    Balance = 1,  // by hand
};

/** @brief How much of an object's place a sound follows. */
enum class AkSpatialization : uint8_t
{
    None = 0,
    Position = 1,
    PositionAndDirection = 2, // the game has none
};

/** @brief How a node stands in space (0x1409D48B0, read). */
struct AkPositioning
{
    bool m_bIsOwn = false; // else the parent's
    bool m_bIsListenerRelative = false;
    AkPannerType m_PannerType = AkPannerType::Speakers;
    AkSpatialization m_Spatialization = AkSpatialization::None;
    bool m_bIsAttenuated = false;
    bool m_bLoopsPath = false;
    std::vector<AkPathVertex> m_Path; // empty: it stays where its object is
};

/** @brief All that decides how loud a sound is in which speaker, but for distances. */
struct AkSoundPlacing
{
    const AkPositioning* m_pPositioning = nullptr;
    uint32_t m_AttenuationId = 0; // 0: none
    float m_SpaceShare = 1.0f;    // the rest is mixed in as if it were not in space
    AkBalance m_Balance;
};

/** @brief Up to four buses that get a copy of the sound. */
struct AkAuxSends
{
    uint8_t m_Bits = 0;
    uint32_t m_BusIds[4] = {};
};

/** @brief How many sounds there may be at once below a node or a bus. The flags as in 0x1409EE430 (read). */
struct AkInstanceLimit
{
    uint16_t m_MaxInstances = 0; // 0: any number
    bool m_bKillsNewest = false; // of two equally important ones the older one stays
    bool m_bUsesVirtual = false; // what is too much only falls silent
    bool m_bIsGlobal = false;    // else for every object of the game by itself
    bool m_bIgnoresParent = false;
};

/** @brief Where a sound goes on that was not heard for a while. */
enum class AkVirtualQueueBehavior : uint8_t
{
    FromBeginning = 0,
    FromElapsedTime = 1,
    Resume = 2,
};

/** @brief What becomes of a sound that is too quiet to be heard. */
enum class AkBelowThresholdBehavior : uint8_t
{
    ContinueToPlay = 0,
    KillVoice = 1,
    SetAsVirtualVoice = 2,
    KillIfOneShotElseVirtual = 3,
};

/** @brief How many instances of a node there may be, and what becomes of those that are too many or too quiet. */
struct AkAdvancedSettings
{
    AkInstanceLimit m_Limit;
    bool m_bOverridesVirtual = false;
    AkVirtualQueueBehavior m_VirtualQueueBehavior = AkVirtualQueueBehavior::FromBeginning;
    AkBelowThresholdBehavior m_BelowThresholdBehavior = AkBelowThresholdBehavior::ContinueToPlay;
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
    const CAkNodeModifiers& GetModifiers(void) const noexcept { return m_Modifiers; }

    /** @brief Its own place, or that of the next one above that has one. 0x1409D1110 and 0x1409D05A0 (read). */
    AkSoundPlacing GetPlacing(void) const noexcept;

    /** @brief Volume and make-up gain of this node, of all above it and of the buses, in decibels. RTPCs and states are not in it yet. */
    float GetTotalVolumeDb(void) const noexcept;

    /** @brief This node, all above it and the buses, as they are now. Slot 42 (0x1409ED1C0, read). */
    AkSoundParams GetAudioParameters(const AkParamContext& Context) const noexcept;

    /** @brief The effects that every sound of this node gets: its own, or those of the next one above that has some to say. 0x1409E9040. */
    const std::vector<AkFxSlot>& GetEffects(void) const noexcept;

    /** @brief The random parts, chosen anew for every sound, of this node and of all above it. */
    AkSoundParams ChooseRangedParameters(void) const noexcept;

    /**
     * @brief 0 to 100: its own, or that of the next one above that has one to say. 0x1409D1320 (read).
     * @param RadiusShare how far away it is, 1 at the attenuation's radius and behind it: what is far away counts less
     */
    float GetPriority(const AkParamContext& Context, float RadiusShare) const noexcept;
    const AkInstanceLimit& GetLimit(void) const noexcept { return m_Settings.m_Limit; }

    /** @brief What happens when it cannot be heard: its own settings, or those of the next one above that has some. 0x1409EDBD0 (read). */
    const AkAdvancedSettings& GetVirtualSettings(void) const noexcept;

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
    bool m_bOverridesEffects = false;
    bool m_bOverridesAttachment = false;
    uint8_t m_PriorityAndMidiBits = 0;
    std::vector<AkFxSlot> m_Effects;
    CAkNodeModifiers m_Modifiers;
    std::vector<AkRangedProp> m_RangedProps;
    AkPositioning m_Positioning;
    AkAuxSends m_AuxSends;
    AkAdvancedSettings m_Settings;
};

class CAkBus;

/** @brief How the sound of a bus takes back the volume of another while it is there. */
struct AkDuckInfo
{
    uint32_t m_TargetBusId;
    CAkBus* m_pTarget;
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
    static constexpr size_t kSendCount = 4;

    CAkBus(uint32_t Id, bool IsAuxiliary) noexcept : CAkIndexable(Id), m_bIsAuxiliary(IsAuxiliary) {}

    bool SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index);

    /** @brief Once all buses are there: one can send to another that comes later in the bank. */
    void ResolveSends(const CAkAudioLibIndex& Index);

    float GetTotalVolumeDb(void) const noexcept;
    const CAkBus* GetParent(void) const noexcept { return m_pParent; }

    /** @brief Whether sounds are mixed in it; else it is only a part of their way. 0x14099A1A0 (read). */
    bool IsMixing(void) const noexcept;

    bool IsAuxiliary(void) const noexcept { return m_bIsAuxiliary; }

    /** @brief The next one above that mixes; null for the highest. */
    const CAkBus* FindMixingParent(void) const noexcept;

    /** @brief AkSpeaker; 0 for as many as the one above it. */
    uint32_t GetSpeakers(void) const noexcept;
    const std::vector<AkFxSlot>& GetEffects(void) const noexcept { return m_Effects; }
    const std::array<const CAkBus*, kSendCount>& GetSendTargets(void) const noexcept { return m_SendTargets; }

    /** @brief From this one to the next that mixes: its own volume, and those in between. 0x1409D2E40 (read). */
    AkBusOutput GetOutput(const AkParamContext& Context) const noexcept;
    float GetSendVolumeDb(size_t Index, const AkParamContext& Context) const noexcept
    {
        return m_Modifiers.GetSendVolumeDb(static_cast<uint32_t>(Index), Context);
    }

    /** @brief What it does to every sound that goes through it, whether it mixes or not. 0x140999300 (read). */
    void AddTo(AkSoundParams& Params, const AkParamContext& Context) const noexcept;

    /** @brief What it does to what is mixed in it, or before the next bus that mixes. */
    void AddTo(AkBusOutput& Output, const AkParamContext& Context) const noexcept;

    const AkInstanceLimit& GetLimit(void) const noexcept { return m_Limit; }
    bool HasDucks(void) const noexcept { return !m_Ducks.empty(); }

    /**
     * @brief Takes back the volume of its targets while something plays in it, and for a time after that. Once a tick. 0x14099A0A0,
     * 0x140998670 and 0x14099C7D0 (read).
     */
    void UpdateDucking(bool IsPlaying, uint32_t Tick);

    CAkNodeModifiers& GetModifiers(void) noexcept { return m_Modifiers; }
    const CAkNodeModifiers& GetModifiers(void) const noexcept { return m_Modifiers; }

private:
    enum class DuckState : uint8_t
    {
        None,
        Ducking,
        Recovering, // nothing plays any more, but the others stay as they are for a while
    };

    /** @brief How much others take back of its volume: the lowest it may get, or all of them together. */
    float GetDuckedVolumeDb(uint8_t Prop, uint32_t Tick) const noexcept;

    bool m_bIsAuxiliary;
    CAkBus* m_pParent = nullptr;
    AkAuxSends m_AuxSends;
    std::array<const CAkBus*, kSendCount> m_SendTargets = {};
    uint32_t m_DeviceShareSetId = 0; // of the highest bus: its output
    CAkNodeModifiers m_Modifiers;
    AkInstanceLimit m_Limit;
    uint32_t m_ChannelConfig = 0;
    int32_t m_RecoveryTime = 0; // milliseconds, from the end of its sounds to the end of its ducking
    float m_MaxDuckVolumeDb = 0.0f;
    std::vector<AkDuckInfo> m_Ducks;
    DuckState m_DuckState = DuckState::None; // +0x174
    uint32_t m_RecoveredTick = 0;
    std::map<std::pair<uint32_t, uint8_t>, CAkTransition> m_DuckedBy; // by bus and property; +0x110 and +0x138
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
