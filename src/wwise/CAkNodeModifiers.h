#pragma once

#include <map>
#include <utility>
#include <vector>

#include "wwise/AkPropBundle.h"
#include "wwise/AkTypes.h"
#include "wwise/CAkTransition.h"

class CAkModulator;
class CAkRTPCMgr;
class CAkState;

template <typename T>
class CAkIndexItem;

/** @brief A curve point of an RTPC: from a game value to a property. */
struct AkRtpcPoint
{
    float m_From;
    float m_To;
    uint32_t m_Interpolation; // 9: stays as it is until the next point
};

/** @brief The curve's height at Value, before it and behind it as at its ends. 0x140981080 (read). */
float AkEvaluateCurve(const std::vector<AkRtpcPoint>& Points, float Value) noexcept;

/** @brief What a curve's height stands for. */
enum AkCurveScaling : uint8_t
{
    AkCurveScaling_None = 0,
    AkCurveScaling_Volume = 2, // -1 to 0 to 1: from silence to unchanged to as loud as can be
    AkCurveScaling_PowerOfTen = 3,
    AkCurveScaling_Decibels = 4,
};

/** @brief The height as what it stands for. The other half of 0x140981080 (read). */
float AkScaleCurveHeight(float Height, uint8_t Scaling) noexcept;

/** @brief The numbers of the properties that game values and states change; not the same as AkPropId (0x140D2A6E0, measured). */
enum AkParamId : uint32_t
{
    AkParamId_Volume = 0,
    AkParamId_Pitch = 2,
    AkParamId_LowPass = 3,
    AkParamId_HighPass = 4,
    AkParamId_BusVolume = 5,
    AkParamId_InitialDelay = 6,
    AkParamId_MakeUpGain = 7,
    AkParamId_Priority = 17,
    AkParamId_UserAuxSendVolume0 = 39, // and three more
    AkParamId_OutputBusVolume = 43,
    AkParamId_OutputBusHighPass = 44,
    AkParamId_OutputBusLowPass = 45,
};

/** @brief A property that follows a value of the game. */
struct AkRtpcSubscription
{
    static constexpr uint8_t kGameValue = 0; // m_Type
    static constexpr uint8_t kModulator = 2; // m_RtpcId is one; 1 is a value of MIDI

    uint32_t m_RtpcId;
    uint8_t m_Type;
    uint8_t m_Accumulation; // 2: added, 3: multiplied
    uint32_t m_ParamId;
    uint32_t m_CurveId;
    uint8_t m_Scaling;
    std::vector<AkRtpcPoint> m_Points;
    bool m_bIsGain = false; // a volume that follows a modulator frame by frame, and not here

    /** @brief The curve's height at Value, scaled. 0x140981080 (read). */
    float Evaluate(float Value) const noexcept;
};

/** @brief The list of RTPCs at the end of the records of nodes, buses and plug-ins. */
std::vector<AkRtpcSubscription> ReadRtpcList(AkRecordReader& Record);

/** @brief A group of states that a node follows. */
struct AkStateGroupChunk
{
    uint32_t m_GroupId;
    uint8_t m_SyncType;                                  // when the music lets it change
    std::vector<std::pair<uint32_t, uint32_t>> m_States; // a state, and the object with its properties
    std::map<uint32_t, CAkTransition> m_Current;         // by AkParamId: what the group adds now
};

class AkSoundModulation;

/** @brief For whom and when a property is asked for. */
struct AkParamContext
{
    const CAkRTPCMgr& m_Values;
    AkGameObjectId m_ObjectId;
    uint32_t m_Tick;
    const AkSoundModulation* m_pModulation = nullptr; // of the sound that asks
};

/** @brief What is done to a sound on the way out of a bus that mixes, or into the first one. */
struct AkBusOutput
{
    float m_VolumeDb = 0.0f;
    float m_MuteRatio = 1.0f;
    float m_LowPass = 0.0f; // 0 to 100
    float m_HighPass = 0.0f;
};

class CAkBus;

/** @brief What a sound is played with, summed up over all nodes and buses above it. */
struct AkSoundParams
{
    float m_VolumeDb = 0.0f;
    float m_MuteRatio = 1.0f;
    float m_PitchCents = 0.0f;
    float m_LowPass = 0.0f; // 0 to 100
    float m_HighPass = 0.0f;
    AkBusOutput m_Output;           // as far as the bus that it is mixed into
    const CAkBus* m_pBus = nullptr; // that bus; null for the output itself
};

/**
 * @brief The properties of a node or a bus with all that changes them while the game runs: actions, for everything or for one object
 * (after Wwise's CAkSIS: 0x1409D1800, 0x1409F8B90, 0x1409D4BC0 and 0x1409D4E10, read), values of the game, and states.
 */
class CAkNodeModifiers
{
public:
    /** @brief The two lists at the end of every node's and bus's record: RTPCs. 0x1409D4490 and 0x14099BAD0 (read). */
    void ReadRtpcs(AkRecordReader& Record);
    void ReadStateChunk(AkRecordReader& Record);

    /** @brief Tells the curves apart that a modulator moves frame by frame, and tells the modulator. 0x14098D630 (read). */
    void ResolveModulators(const CAkIndexItem<CAkModulator>& Modulators);
    const std::vector<AkRtpcSubscription>& GetRtpcs(void) const noexcept { return m_Rtpcs; }

    /** @param ObjectId kAkInvalidGameObject for everything */
    void SetAkProp(AkPropId Prop, AkGameObjectId ObjectId, AkValueMeaning Meaning, float Value, uint32_t Milliseconds,
                   AkCurveInterpolation Curve, uint32_t Tick);
    void SetMuteRatio(AkGameObjectId ObjectId, float Ratio, uint32_t Milliseconds, AkCurveInterpolation Curve, uint32_t Tick);

    /** @brief Moves what a group adds to what it has in the new state; null for a state without properties. 0x140983050 (read). */
    void SetState(uint32_t GroupId, const CAkState* State, uint32_t Milliseconds, uint32_t Tick);
    void SetUsesStates(bool IsUsed) noexcept { m_bUsesStates = IsUsed; }

    /** @brief 0x1409D1570 and 0x1409CF580 (read): the bank's value, the game's values, states and actions, all added up. */
    void AddTo(AkSoundParams& Params, const AkParamContext& Context) const noexcept;

    /** @brief The same for what only holds as far as the next bus that mixes. */
    void AddTo(AkBusOutput& Output, const AkParamContext& Context) const noexcept;

    /** @brief How loud the part is that a bus sends to another one. */
    float GetSendVolumeDb(uint32_t Index, const AkParamContext& Context) const noexcept;
    float GetInitialDelay(const AkParamContext& Context) const noexcept;
    float GetPriority(const AkParamContext& Context) const noexcept;

    /** @brief The changes by actions, for everything and for that object together. */
    float GetOffset(AkPropId Prop, AkGameObjectId ObjectId, uint32_t Tick) const noexcept;
    float GetMuteRatio(AkGameObjectId ObjectId, uint32_t Tick) const noexcept;

    const std::vector<AkStateGroupChunk>& GetStateGroups(void) const noexcept { return m_StateGroups; }

    AkPropBundle m_Props; // the bank's own values

private:
    using Key = std::pair<AkPropId, AkGameObjectId>;

    /** @brief One property from all its sources but the actions on one object. */
    float Sum(AkPropId Prop, AkParamId Param, const AkParamContext& Context) const noexcept;

    std::vector<AkRtpcSubscription> m_Rtpcs;
    std::vector<uint32_t> m_StateParams; // which properties the states change, by AkParamId
    std::vector<AkStateGroupChunk> m_StateGroups;
    std::map<Key, CAkTransition> m_Offsets;
    std::map<AkGameObjectId, CAkTransition> m_MuteRatios;
    bool m_bUsesStates = true;
};
