#include "wwise/CAkMusicNode.h"

#include "wwise/CAkAudioLibIndex.h"
#include "wwise/CAkAudioMgr.h"

/*
 * The order of the fields was found on the game's banks, where every record of these kinds ends exactly where its size says; the functions
 * that read them (0x140A371D0 for tracks, 0x140A3B2E0) are not read line by line yet.
 */

static AkMusicFade ReadFade(AkRecordReader& Record)
{
    AkMusicFade Fade;
    Fade.m_TransitionTime = Record.Read<int32_t>();
    Fade.m_Curve = Record.Read<uint32_t>();
    Fade.m_Offset = Record.Read<int32_t>();

    return Fade;
}

bool CAkMusicNode::SetMusicNodeParams(AkRecordReader& Record, CAkAudioLibIndex& Index)
{
    m_MidiFlags = Record.Read<uint8_t>();

    if (!SetNodeBaseParams(Record, Index))
    {
        return false;
    }

    ReadChildren(Record, Index);

    m_Meter.m_GridPeriod = Record.Read<double>();
    m_Meter.m_GridOffset = Record.Read<double>();
    m_Meter.m_Tempo = Record.Read<float>();
    m_Meter.m_BeatsPerBar = Record.Read<uint8_t>();
    m_Meter.m_BeatValue = Record.Read<uint8_t>();
    m_Meter.m_bIsOwn = Record.Read<uint8_t>() != 0;
    m_Stingers.resize(Record.ReadCount<uint32_t>(sizeof(AkStinger)));

    for (AkStinger& Stinger : m_Stingers)
    {
        Stinger = Record.Read<AkStinger>();
    }

    return Record.IsFine();
}

bool CAkMusicNode::PlayInternal(CAkAudioMgr& Engine, const AkPlayParams& Params)
{
    return Engine.PlayMusic(*this, Params);
}

bool CAkMusicTransAware::SetMusicTransNodeParams(AkRecordReader& Record, CAkAudioLibIndex& Index)
{
    static constexpr size_t kMinRuleSize = 56;

    if (!SetMusicNodeParams(Record, Index))
    {
        return false;
    }

    m_Rules.resize(Record.ReadCount<uint32_t>(kMinRuleSize));

    for (AkMusicTransitionRule& Rule : m_Rules)
    {
        for (std::vector<int32_t>* Ids : { &Rule.m_SourceIds, &Rule.m_TargetIds })
        {
            Ids->resize(Record.ReadCount<uint32_t>(sizeof(int32_t)));

            for (int32_t& Id : *Ids)
            {
                Id = Record.Read<int32_t>();
            }
        }

        Rule.m_SourceFade = ReadFade(Record);
        Rule.m_SyncType = Record.Read<uint32_t>();
        Rule.m_SourceCueFilterHash = Record.Read<uint32_t>();
        Rule.m_bPlaysPostExit = Record.Read<uint8_t>() != 0;

        Rule.m_TargetFade = ReadFade(Record);
        Rule.m_TargetCueFilterHash = Record.Read<uint32_t>();
        Rule.m_JumpToId = Record.Read<uint32_t>();
        Rule.m_JumpToType = Record.Read<uint16_t>();
        Rule.m_EntryType = Record.Read<uint16_t>();
        Rule.m_bPlaysPreEntry = Record.Read<uint8_t>() != 0;
        Rule.m_bMatchesSourceCueName = Record.Read<uint8_t>() != 0;

        if (Record.Read<uint8_t>() != 0)
        {
            Rule.m_TransitionSegmentId = Record.Read<uint32_t>();
            Rule.m_TransitionFadeIn = ReadFade(Record);
            Rule.m_TransitionFadeOut = ReadFade(Record);
            Rule.m_bTransitionPreEntry = Record.Read<uint8_t>() != 0;
            Rule.m_bTransitionPostExit = Record.Read<uint8_t>() != 0;
        }
    }

    return Record.IsFine();
}

bool CAkMusicTrack::SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index)
{
    static constexpr size_t kSourceSize = 14;
    static constexpr size_t kPlaylistItemSize = 3 * sizeof(uint32_t) + 4 * sizeof(double);
    static constexpr uint8_t kSwitchTrack = 3;
    static constexpr size_t kSwitchTransitionSize = 28;

    Record.Skip(sizeof(uint8_t)); // MIDI bits
    m_Sources.resize(Record.ReadCount<uint32_t>(kSourceSize));

    for (AkBankSourceData& Source : m_Sources)
    {
        Source.Read(Record, false);
    }

    m_Playlist.resize(Record.ReadCount<uint32_t>(kPlaylistItemSize));

    for (AkTrackSrcInfo& Item : m_Playlist)
    {
        Item.m_SubTrack = Record.Read<uint32_t>();
        Item.m_SourceId = Record.Read<uint32_t>();
        Item.m_EventId = Record.Read<uint32_t>();
        Item.m_PlayAt = Record.Read<double>();
        Item.m_BeginTrim = Record.Read<double>();
        Item.m_EndTrim = Record.Read<double>();
        Item.m_SourceDuration = Record.Read<double>();
    }

    m_SubTrackCount = !m_Playlist.empty() ? Record.Read<uint32_t>() : 0;

    for (uint32_t Left = Record.ReadCount<uint32_t>(3 * sizeof(uint32_t)); Left > 0; --Left) // curves over a clip, not used yet
    {
        Record.Skip(2 * sizeof(uint32_t));
        Record.Skip(uint64_t{ Record.ReadCount<uint32_t>(sizeof(AkRtpcPoint)) } * sizeof(AkRtpcPoint));
    }

    if (!SetNodeBaseParams(Record, Index))
    {
        return false;
    }

    m_TrackType = Record.Read<uint8_t>();

    if (m_TrackType == kSwitchTrack)
    {
        Record.Skip(sizeof(uint8_t) + 2 * sizeof(uint32_t));
        Record.Skip(uint64_t{ Record.ReadCount<uint32_t>(sizeof(uint32_t)) } * sizeof(uint32_t));
        Record.Skip(kSwitchTransitionSize);
    }

    Record.Skip(sizeof(int32_t)); // how far ahead it is read

    return Record.IsAtEnd();
}

bool CAkMusicSegment::SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index)
{
    static constexpr uint32_t kEntryCueId = 0x0298DF12;
    static constexpr uint32_t kExitCueId = 0x5BBBD648;
    static constexpr size_t kMinMarkerSize = 2 * sizeof(uint32_t) + sizeof(double);

    if (!SetMusicNodeParams(Record, Index))
    {
        return false;
    }

    m_Duration = Record.Read<double>();
    m_ExitCue = m_Duration;

    for (uint32_t Left = Record.ReadCount<uint32_t>(kMinMarkerSize); Left > 0; --Left)
    {
        const uint32_t MarkerId = Record.Read<uint32_t>();
        const double Position = Record.Read<double>();
        Record.Skip(Record.ReadCount<uint32_t>(1)); // its name

        m_EntryCue = MarkerId == kEntryCueId ? Position : m_EntryCue;
        m_ExitCue = MarkerId == kExitCueId ? Position : m_ExitCue;
    }

    return Record.IsAtEnd();
}

bool CAkMusicRanSeqCntr::SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index)
{
    static constexpr size_t kItemSize = 30;

    if (!SetMusicTransNodeParams(Record, Index))
    {
        return false;
    }

    m_Playlist.resize(Record.ReadCount<uint32_t>(kItemSize));

    for (AkMusicRanSeqPlaylistItem& Item : m_Playlist)
    {
        Item.m_SegmentId = Record.Read<uint32_t>();
        Item.m_PlaylistItemId = Record.Read<uint32_t>();
        Item.m_ChildCount = Record.Read<uint32_t>();
        Item.m_Order = Record.Read<uint32_t>();
        Item.m_LoopCount = Record.Read<int16_t>();
        Item.m_LoopRangeMinimum = Record.Read<int16_t>();
        Item.m_LoopRangeMaximum = Record.Read<int16_t>();
        Item.m_Weight = Record.Read<uint32_t>();
        Item.m_AvoidRepeatCount = Record.Read<uint16_t>();
        Item.m_bUsesWeight = Record.Read<uint8_t>() != 0;
        Item.m_bShuffles = Record.Read<uint8_t>() != 0;
    }

    return Record.IsAtEnd();
}

bool CAkMusicSwitchCntr::SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index)
{
    if (!SetMusicTransNodeParams(Record, Index))
    {
        return false;
    }

    m_bContinuesPlayback = Record.Read<uint8_t>() != 0;
    m_Arguments.resize(Record.ReadCount<uint32_t>(sizeof(uint32_t) + sizeof(uint8_t)));

    for (Argument& Level : m_Arguments)
    {
        Level.m_GroupId = Record.Read<uint32_t>();
    }

    for (Argument& Level : m_Arguments)
    {
        Level.m_GroupType = Record.Read<uint8_t>();
    }

    const uint32_t TreeSize = Record.Read<uint32_t>();
    m_TreeMode = Record.Read<uint8_t>();
    m_Tree.resize(Record.CheckCount(TreeSize / sizeof(AkDecisionTreeNode), sizeof(AkDecisionTreeNode)));

    for (AkDecisionTreeNode& Node : m_Tree)
    {
        Node = Record.Read<AkDecisionTreeNode>();
    }

    return Record.IsAtEnd();
}
