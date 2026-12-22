#pragma once

#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

#include "wwise/CAkAction.h"
#include "wwise/CAkParameterNodeBase.h"

class CAkContinuation;

/** @brief What a node is played with. After Wwise's class of that name (0x140A15020, read). */
struct AkPlayParams
{
    AkPendingAction m_Cause; // whose object, event and time it takes
    uint32_t m_FadeTime = 0; // milliseconds
    AkCurveInterpolation m_FadeCurve = AkCurveInterpolation::Linear;
    std::shared_ptr<CAkContinuation> m_Continuation; // what comes when this is over
};

/** @brief Where a sequence stands. 0x1409C2D90 and 0x1409C1960 (read). */
class AkSequenceInfo
{
public:
    /** @brief The next place. IsRoundOver is set when it starts again. */
    uint16_t GetNext(uint16_t Count, bool TurnsBack, bool& IsRoundOver) noexcept;

private:
    bool m_bIsForward = true; // +8
    int16_t m_Position = -1;  // +0x0A
};

/** @brief One child in the list of a random or sequence container. */
struct AkPlaylistItem
{
    uint32_t m_NodeId;
    int32_t m_Weight; // 50000 is the usual one
};

/**
 * @brief What a random container remembers: which children it has played, and which it must not play again yet. 0x1409C2A30 and
 * 0x1409C3AA0 (read).
 */
class AkRandomInfo
{
public:
    explicit AkRandomInfo(const std::vector<AkPlaylistItem>& Items);

    /** @brief True when every child has had its turn, or nothing was chosen yet and IsRoundOver has not been asked for. */
    bool IsRoundOver(void) const noexcept { return m_LeftInRound == 0; }
    void StartRound(bool IsShuffled);

    /** @param AvoidCount so many of the last ones are not chosen again */
    uint16_t Choose(bool IsShuffled, bool IsWeighted, uint16_t AvoidCount);

private:
    int32_t GetWeight(uint16_t Item) const noexcept { return (*m_pItems)[Item].m_Weight; }
    void Block(uint16_t Item, uint16_t AvoidCount, bool IsShuffled);

    const std::vector<AkPlaylistItem>* m_pItems; // the container's
    std::vector<bool> m_Played;
    std::vector<bool> m_Blocked;
    std::deque<uint16_t> m_Avoided;
    int64_t m_TotalWeight = 0;
    int64_t m_RemainingWeight = 0; // +0x0C
    int32_t m_RemainingItems = 0;  // +0x10
    int32_t m_LeftInRound = 0;     // +0x12
};

/** @brief Plays one of its children, or one after the other. After Wwise's class of that name (0x1409C31D0 and 0x1409C2340, read). */
class CAkRanSeqCntr final : public CAkContainerBase
{
public:
    using Choice = std::variant<std::monostate, AkSequenceInfo, AkRandomInfo>;

    explicit CAkRanSeqCntr(uint32_t Id) noexcept : CAkContainerBase(Id, AkHircType::RanSeqCntr) {}

    bool SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index) override;
    bool PlayInternal(CAkAudioMgr& Engine, const AkPlayParams& Params) override;

    /** @brief The child for the next time; nothing for an empty container. The container remembers. 0x1409C1960 (read). */
    std::optional<uint32_t> ChooseStep(AkGameObjectId ObjectId);

    /** @brief The next child of one run. RoundsLeft counts down at every new round; nothing when there is none left. 0x1409C1BD0 (read). */
    std::optional<uint32_t> ChooseNext(Choice& Memory, int32_t& RoundsLeft) const;

    /** @brief How many rounds a run has, by chance if the bank says so; negative for no end. 0x1409C0AA0 (read). */
    int32_t ChooseRoundCount(void) const noexcept;

private:
    enum class Mode : uint8_t
    {
        Random = 0,
        Sequence = 1,
    };

    enum Flags : uint8_t
    {
        Flag_ResetsAtEachPlay = 1 << 1,
        Flag_TurnsBack = 1 << 2,
        Flag_IsContinuous = 1 << 3,
        Flag_IsGlobal = 1 << 4, // one memory for all objects
    };

    static constexpr int32_t kUsualWeight = 50000;

    Choice CreateMemory(void) const;
    uint16_t ChooseIndex(Choice& Memory, bool& IsRoundOver) const;

    uint16_t m_LoopCount = 1; // +0x104; 0: forever
    uint16_t m_LoopCountMinimum = 0;
    uint16_t m_LoopCountMaximum = 0;
    float m_TransitionTime = 0.0f; // milliseconds
    uint16_t m_AvoidRepeatCount = 0;
    uint8_t m_TransitionMode = 0; // 0: none; 1, 2: cross fade; 3: a pause; 4: on the sample; 5: at a fixed rate
    bool m_bIsShuffled = false;
    bool m_bIsWeighted = false;
    Mode m_Mode = Mode::Random;
    uint8_t m_Flags = 0;
    std::vector<AkPlaylistItem> m_Playlist;
    std::map<AkGameObjectId, Choice> m_Memories; // by object; kAkInvalidGameObject for the common one
};

/** @brief Plays what belongs to a switch or a state. After Wwise's class of that name (0x140A0B0C0 and 0x140A0A510, read). */
class CAkSwitchCntr final : public CAkContainerBase
{
public:
    explicit CAkSwitchCntr(uint32_t Id) noexcept : CAkContainerBase(Id, AkHircType::SwitchCntr) {}

    bool SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index) override;
    bool PlayInternal(CAkAudioMgr& Engine, const AkPlayParams& Params) override;

private:
    static constexpr uint8_t kGroupOfStates = 1;

    uint8_t m_GroupType = 0; // +0x108
    uint32_t m_GroupId = 0;
    uint32_t m_DefaultId = 0;                                // +0x110
    std::map<uint32_t, std::vector<uint32_t>> m_NodesByCase; // +0x118
};

/** @brief Plays all its children at once. After Wwise's class of that name (0x140A0D440 and 0x140A0C640, read); layers are not built. */
class CAkLayerCntr final : public CAkContainerBase
{
public:
    explicit CAkLayerCntr(uint32_t Id) noexcept : CAkContainerBase(Id, AkHircType::LayerCntr) {}

    bool SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index) override;
    bool PlayInternal(CAkAudioMgr& Engine, const AkPlayParams& Params) override;
};

/**
 * @brief A run of a continuous container: when all that it has started is over, the next child comes. Runs can lie in one another. Stands
 * for Wwise's CAkContinuationList and CAkContinuousPBI (0x1409EE080, read), which prepare the next child before the end of the one that
 * plays; ours starts it with the next step of the engine.
 */
class CAkContinuation : public std::enable_shared_from_this<CAkContinuation>
{
public:
    CAkContinuation(const CAkRanSeqCntr& Container, AkPlayParams Outer) noexcept
        : m_Container(Container), m_Outer(std::move(Outer)), m_RoundsLeft(Container.ChooseRoundCount())
    {
    }

    /** @brief A sound, a run inside this one or a delayed start: each is let go of once. */
    void AddUser(void) noexcept { ++m_UserCount; }
    void RemoveUser(void) noexcept { --m_UserCount; }

    /** @brief Something it has started is over; what comes next is started. */
    void Release(CAkAudioMgr& Engine);

    /** @brief Starts the next child. False when the run is over, or its children have nothing to play. */
    bool PlayNext(CAkAudioMgr& Engine);

private:
    const CAkRanSeqCntr& m_Container;
    AkPlayParams m_Outer; // what the container itself was played with
    CAkRanSeqCntr::Choice m_Memory;
    int32_t m_RoundsLeft;
    uint32_t m_UserCount = 0;
    bool m_bIsFirst = true;
};

/** @brief A node whose turn comes later. After Wwise's class of that name, 0x503 (0x1409F2EC0, read at its callers). */
class CAkActionPlayAndContinue final : public CAkAction
{
public:
    CAkActionPlayAndContinue(const AkNodeRef& Target, AkPlayParams Params) noexcept;

    void Execute(CAkAudioMgr& Engine, const AkPendingAction& Pending) override;

private:
    static constexpr uint16_t kType = 0x0503;

    AkPlayParams m_Params;
};
