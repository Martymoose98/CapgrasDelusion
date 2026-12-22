#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "wwise/CAkParameterNodeBase.h"

/** @brief The beat of a piece of music; durations in frames, 0 for none (0x140A371D0, read). */
struct AkMusicGrid
{
    uint32_t m_BeatDuration = 0; // +4
    uint32_t m_BarDuration = 0;  // +8
    uint32_t m_GridDuration = 0; // +0x0C
    uint32_t m_GridOffset = 0;   // +0x10
};

/** @brief A short piece that a trigger plays over the music. */
struct AkStinger
{
    uint32_t m_TriggerId;
    uint32_t m_SegmentId;
    uint32_t m_SyncType;
    uint32_t m_CueFilterHash;
    uint32_t m_DontRepeatTime;
    uint32_t m_LookAheadCount;
};

/** @brief A fade: how long, along which curve, and how far from the change. */
struct AkMusicFade
{
    int32_t m_TransitionTime = 0; // milliseconds
    AkCurveInterpolation m_Curve = AkCurveInterpolation::Linear;
    int32_t m_Offset = 0; // frames

    /** @brief From the start of a fade to the change that it belongs to. Negative when it begins only behind it. */
    int32_t GetLeadTime(void) const noexcept
    {
        return static_cast<int32_t>(int64_t{ m_TransitionTime } * kAkSampleRate / kAkMillisecondsPerSecond) - m_Offset;
    }
};

/** @brief Where a piece of music may be left. The numbers are the banks'. */
enum class AkSyncType : uint32_t
{
    Immediate = 0,
    Grid = 1,
    Bar = 2,
    Beat = 3,
    Cue = 4,       // any one, the entry and the exit included
    CustomCue = 5, // only those between them
    EntryCue = 6,
    ExitCue = 7,
};

/** @brief Where the next piece of music is entered. */
enum class AkEntryType : uint16_t
{
    EntryCue = 0,
    SameTime = 1, // as far in as the old one is
    CustomCue = 2,
    AnyCue = 3,
};

/** @brief Which piece of a playlist is entered. */
enum class AkJumpToType : uint16_t
{
    Start = 0,
    Item = 1,
    LastPlayed = 2,
    Next = 3,
};

/** @brief How one piece of music gives way to another. -1 among the sources or the targets stands for any, 0 for none. */
struct AkMusicTransitionRule
{
    static constexpr int32_t kAny = -1;

    std::vector<int32_t> m_SourceIds;
    std::vector<int32_t> m_TargetIds;
    AkMusicFade m_SourceFade;
    AkSyncType m_SyncType = AkSyncType::Immediate;
    uint32_t m_SourceCueFilterHash = 0;
    bool m_bPlaysPostExit = false;
    AkMusicFade m_TargetFade;
    uint32_t m_TargetCueFilterHash = 0;
    uint32_t m_JumpToId = 0;
    AkJumpToType m_JumpToType = AkJumpToType::Start;
    AkEntryType m_EntryType = AkEntryType::EntryCue;
    bool m_bPlaysPreEntry = false;
    bool m_bMatchesSourceCueName = false;
    uint32_t m_TransitionSegmentId = 0; // 0: none in between
    AkMusicFade m_TransitionFadeIn;
    AkMusicFade m_TransitionFadeOut;
    bool m_bTransitionPreEntry = false;
    bool m_bTransitionPostExit = false;
};

/** @brief What segments, playlists and switches of the music have in common. After Wwise's class of that name. */
class CAkMusicNode : public CAkContainerBase
{
public:
    using CAkContainerBase::CAkContainerBase;

    /** @brief Its own or that of the next node above that has one. 0x140A369B0 (read). */
    const AkMusicGrid& GetGrid(void) const noexcept;

    bool PlayInternal(CAkAudioMgr& Engine, const AkPlayParams& Params) override;

protected:
    bool SetMusicNodeParams(AkRecordReader& Record, CAkAudioLibIndex& Index);

private:
    uint8_t m_MidiFlags = 0;
    bool m_bHasOwnGrid = false;
    AkMusicGrid m_Grid;
    std::vector<AkStinger> m_Stingers;
};

/** @brief A music node that goes from one child to another. */
class CAkMusicTransAware : public CAkMusicNode
{
public:
    using CAkMusicNode::CAkMusicNode;

    /** @brief The last rule that fits, else the first one. For a playlist, between two of its segments. 0x140A32010 (read). */
    const AkMusicTransitionRule& FindRule(uint32_t SourceId, uint32_t TargetId) const noexcept;

    /**
     * @brief The same between children of a switch container: a rule can name the segment, or a node between it and this container.
     * 0x140A32150 (read).
     * @param SourceNode the segment's parent
     */
    const AkMusicTransitionRule& FindRule(uint32_t SourceId, const CAkParameterNodeBase* SourceNode, uint32_t TargetId,
                                          const CAkParameterNodeBase* TargetNode) const noexcept;

protected:
    bool SetMusicTransNodeParams(AkRecordReader& Record, CAkAudioLibIndex& Index);

private:
    std::vector<AkMusicTransitionRule> m_Rules; // never empty: without any there is one that changes at once
};

/** @brief A piece of a file on a track; frames, counted from the segment's own start (0x140A3A660, read). */
struct AkTrackSrcInfo
{
    uint32_t m_SubTrack = 0;
    uint32_t m_SourceId = 0;
    uint32_t m_EventId = 0;
    int32_t m_PlayAt = 0;
    int32_t m_Duration = 0;
    int32_t m_SourceDuration = 0;
    int32_t m_SourceStart = 0; // where in the file the piece begins
};

/** @brief What a curve over a piece of a file changes. */
enum class AkClipAutomationType : uint32_t
{
    Volume = 0,
    LowPass = 1,
    HighPass = 2,
    FadeIn = 3,
    FadeOut = 4,
};

/** @brief A curve over a piece of a file. */
struct AkClipAutomation
{
    uint32_t m_ClipIndex = 0;
    AkClipAutomationType m_Type = AkClipAutomationType::Volume;
    std::vector<AkRtpcPoint> m_Points; // over frames from the start of the piece
};

class CAkMusicTrack final : public CAkParameterNodeBase
{
public:
    explicit CAkMusicTrack(uint32_t Id) noexcept : CAkParameterNodeBase(Id, AkHircType::MusicTrack) {}

    /** @brief Only its segment plays it. */
    bool PlayInternal(CAkAudioMgr&, const AkPlayParams&) override { return false; }

    bool SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index) override;
    const std::vector<AkBankSourceData>& GetSources(void) const noexcept { return m_Sources; }
    const std::vector<AkTrackSrcInfo>& GetPlaylist(void) const noexcept { return m_Playlist; }

    /** @brief Null when the piece has none of that kind. */
    const AkClipAutomation* FindAutomation(uint32_t ClipIndex, AkClipAutomationType Type) const noexcept;

    /** @brief Null when the bank does not say where it is. */
    const AkBankSourceData* FindSource(uint32_t SourceId) const noexcept;

    /**
     * @brief How long before its first sample a piece has to be begun, so that the disk can keep up. What is in the bank with its first
     * part needs no time, but only when it is played from its start. Retail's own rule (0x140A3A860, read).
     * @param Position from where on the segment is played
     */
    int32_t GetLookAhead(const AkTrackSrcInfo& Clip, int32_t Position) const noexcept;

    /** @brief How long before Position the segment has to be begun because of that. 0x140A3A860 (read). */
    int32_t ComputeMinSrcLookAhead(int32_t Position) const noexcept;

private:
    std::vector<AkBankSourceData> m_Sources;
    std::vector<AkTrackSrcInfo> m_Playlist;
    std::vector<AkClipAutomation> m_Automations;
    uint32_t m_SubTrackCount = 0;
    uint8_t m_TrackType = 0; // 0 all, 1 by chance, 2 in turn, 3 by a switch
    int32_t m_LookAhead = 0; // +0x100, frames
};

/** @brief A named place in a segment. The first one is the entry, the last one the exit. */
struct AkMusicMarker
{
    uint32_t m_Id;
    int32_t m_Position; // frames
};

class CAkMusicSegment final : public CAkMusicNode
{
public:
    explicit CAkMusicSegment(uint32_t Id) noexcept : CAkMusicNode(Id, AkHircType::MusicSegment) {}

    bool SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index) override;

    // Frames. The next segment's entry lies on this one's exit. 0x140A38580, 0x140A37800 and 0x140A38560 (read).
    int32_t GetPreEntryDuration(void) const noexcept { return m_Markers.front().m_Position; }
    int32_t GetActiveDuration(void) const noexcept { return m_Markers.back().m_Position - m_Markers.front().m_Position; }
    int32_t GetPostExitDuration(void) const noexcept { return m_Duration - m_Markers.back().m_Position; }

    /**
     * @brief The next place where the segment may be left. Positions count from its entry. 0x140A37C20 (read).
     * @param CueFilter only markers of that number; 0 for all
     * @param SkipsEntry the place has to lie behind Position, not on it
     */
    std::optional<int32_t> GetExitSyncPos(int32_t Position, AkSyncType Sync, uint32_t CueFilter, bool SkipsEntry) const noexcept;

private:
    int32_t m_Duration = 0;
    std::vector<AkMusicMarker> m_Markers;
};

/** @brief One line of a playlist, which is a tree written down from the top: a group's children follow it. */
struct AkMusicRanSeqPlaylistItem
{
    uint32_t m_SegmentId = 0; // 0 for a group
    uint32_t m_PlaylistItemId = 0;
    uint32_t m_ChildCount = 0;
    uint32_t m_Order = 0; // 0 one after the other, 1 one per round, 2 by chance, 3 one by chance per round
    int16_t m_LoopCount = 1; // 0: forever
    int16_t m_LoopRangeMinimum = 0;
    int16_t m_LoopRangeMaximum = 0;
    uint32_t m_Weight = 0;
    uint16_t m_AvoidRepeatCount = 0;
    bool m_bUsesWeight = false;
    bool m_bShuffles = false;
};

class CAkMusicRanSeqCntr final : public CAkMusicTransAware
{
public:
    explicit CAkMusicRanSeqCntr(uint32_t Id) noexcept : CAkMusicTransAware(Id, AkHircType::MusicRanSeqCntr) {}

    bool SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index) override;
    const std::vector<AkMusicRanSeqPlaylistItem>& GetPlaylist(void) const noexcept { return m_Playlist; }

private:
    std::vector<AkMusicRanSeqPlaylistItem> m_Playlist;
};

/** @brief A branch of a decision tree: its children, or at the lowest level the object that was looked for. */
struct AkDecisionTreeNode
{
    uint32_t m_Key;    // a state or a switch; 0 for any
    uint32_t m_Target; // an object, or the first child in the lower half and the number of children in the upper
    uint16_t m_Weight;
    uint16_t m_Probability;
};

class CAkMusicSwitchCntr final : public CAkMusicTransAware
{
public:
    /** @brief A level of the tree: a group of states or of switches. */
    struct Argument
    {
        uint32_t m_GroupId = 0;
        uint8_t m_GroupType = 0; // 0 a switch, 1 a state
    };

    explicit CAkMusicSwitchCntr(uint32_t Id) noexcept : CAkMusicTransAware(Id, AkHircType::MusicSwitchCntr) {}

    bool SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index) override;
    const std::vector<Argument>& GetArguments(void) const noexcept { return m_Arguments; }

    /** @brief A change to what is playing already leaves it alone. */
    bool ContinuesPlayback(void) const noexcept { return m_bContinuesPlayback; }

    /**
     * @brief Goes down the tree, one group per level: the branch of the value itself, and if that leads nowhere, the one for any value.
     * 0x1409B3B20 and 0x1409B3EA0 (read). Ours has no choice by chance: the game's trees do not ask for one.
     * @return the object, or 0 for none
     */
    uint32_t ResolveAudioNode(std::span<const uint32_t> Values) const noexcept;

private:
    const AkDecisionTreeNode* Resolve(const AkDecisionTreeNode& Parent, std::span<const uint32_t> Values) const noexcept;

    bool m_bContinuesPlayback = false;
    uint8_t m_TreeMode = 0;
    std::vector<Argument> m_Arguments;
    std::vector<AkDecisionTreeNode> m_Tree;
};
