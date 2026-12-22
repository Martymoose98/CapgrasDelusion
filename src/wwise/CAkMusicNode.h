#pragma once

#include <cstdint>
#include <vector>

#include "wwise/CAkParameterNodeBase.h"

/** @brief The beat of a piece of music. */
struct AkMeterInfo
{
    double m_GridPeriod = 0.0; // milliseconds
    double m_GridOffset = 0.0;
    float m_Tempo = 0.0f;
    uint8_t m_BeatsPerBar = 0;
    uint8_t m_BeatValue = 0;
    bool m_bIsOwn = false;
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

/** @brief A fade: how long, along which curve, and how far from the change. Milliseconds. */
struct AkMusicFade
{
    int32_t m_TransitionTime = 0;
    uint32_t m_Curve = 0;
    int32_t m_Offset = 0;
};

/** @brief How one piece of music gives way to another. -1 among the sources or the targets stands for any, 0 for none. */
struct AkMusicTransitionRule
{
    std::vector<int32_t> m_SourceIds;
    std::vector<int32_t> m_TargetIds;
    AkMusicFade m_SourceFade;
    uint32_t m_SyncType = 0;
    uint32_t m_SourceCueFilterHash = 0;
    bool m_bPlaysPostExit = false;
    AkMusicFade m_TargetFade;
    uint32_t m_TargetCueFilterHash = 0;
    uint32_t m_JumpToId = 0;
    uint16_t m_JumpToType = 0;
    uint16_t m_EntryType = 0;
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

    const AkMeterInfo& GetMeter(void) const noexcept { return m_Meter; }

    bool PlayInternal(CAkAudioMgr& Engine, const AkPlayParams& Params) override;

protected:
    bool SetMusicNodeParams(AkRecordReader& Record, CAkAudioLibIndex& Index);

private:
    uint8_t m_MidiFlags = 0;
    AkMeterInfo m_Meter;
    std::vector<AkStinger> m_Stingers;
};

/** @brief A music node that goes from one child to another. */
class CAkMusicTransAware : public CAkMusicNode
{
public:
    using CAkMusicNode::CAkMusicNode;

    const std::vector<AkMusicTransitionRule>& GetRules(void) const noexcept { return m_Rules; }

protected:
    bool SetMusicTransNodeParams(AkRecordReader& Record, CAkAudioLibIndex& Index);

private:
    std::vector<AkMusicTransitionRule> m_Rules;
};

/** @brief A piece of a file on a track; milliseconds. */
struct AkTrackSrcInfo
{
    uint32_t m_SubTrack;
    uint32_t m_SourceId;
    uint32_t m_EventId;
    double m_PlayAt;    // where the file's own start would lie in the segment
    double m_BeginTrim; // cut off its start
    double m_EndTrim;   // cut off its end, as a negative number
    double m_SourceDuration;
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

private:
    std::vector<AkBankSourceData> m_Sources;
    std::vector<AkTrackSrcInfo> m_Playlist;
    uint32_t m_SubTrackCount = 0;
    uint8_t m_TrackType = 0; // 0 all, 1 by chance, 2 in turn, 3 by a switch
};

class CAkMusicSegment final : public CAkMusicNode
{
public:
    explicit CAkMusicSegment(uint32_t Id) noexcept : CAkMusicNode(Id, AkHircType::MusicSegment) {}

    bool SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index) override;

    /** @brief The next segment's entry lies on this one's exit. Milliseconds. */
    double GetEntryCue(void) const noexcept { return m_EntryCue; }
    double GetExitCue(void) const noexcept { return m_ExitCue; }

private:
    double m_Duration = 0.0;
    double m_EntryCue = 0.0;
    double m_ExitCue = 0.0;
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
    const std::vector<AkDecisionTreeNode>& GetTree(void) const noexcept { return m_Tree; }

private:
    bool m_bContinuesPlayback = false;
    uint8_t m_TreeMode = 0;
    std::vector<Argument> m_Arguments;
    std::vector<AkDecisionTreeNode> m_Tree;
};
