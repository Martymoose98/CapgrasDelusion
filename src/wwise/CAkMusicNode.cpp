#include "wwise/CAkMusicNode.h"

#include <algorithm>
#include <cmath>

#include "capgras/Log.h"
#include "wwise/CAkAudioLibIndex.h"
#include "wwise/CAkAudioMgr.h"

static AkMusicFade ReadFade(AkRecordReader& Record)
{
    AkMusicFade Fade;
    Fade.m_TransitionTime = Record.Read<int32_t>();
    Fade.m_Curve = static_cast<AkCurveInterpolation>(Record.Read<uint32_t>());
    Fade.m_Offset = static_cast<int32_t>(int64_t{ Record.Read<int32_t>() } * kAkSampleRate / kAkMillisecondsPerSecond);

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

    // Rounded up to whole frames.
    static constexpr double kSecondsPerMillisecond = 0.001;
    static constexpr double kSecondsPerMinute = 60.0;
    static constexpr double kBeatsPerWholeNote = 4.0; // the tempo counts quarters
    const auto RoundUp = [](double Frames) { return static_cast<uint32_t>(std::ceil(std::max(Frames, 0.0))); };

    const double GridPeriod = Record.Read<double>(); // milliseconds
    const double GridOffset = Record.Read<double>();
    const float Tempo = Record.Read<float>();
    const uint8_t BeatsPerBar = Record.Read<uint8_t>();
    const uint8_t BeatValue = Record.Read<uint8_t>();
    m_bHasOwnGrid = Record.Read<uint8_t>() != 0 && Tempo > 0.0f && BeatValue != 0;

    if (m_bHasOwnGrid)
    {
        m_Grid.m_BeatDuration = RoundUp(kSecondsPerMinute / Tempo * (kBeatsPerWholeNote / BeatValue) * kAkSampleRate);
        m_Grid.m_BarDuration = m_Grid.m_BeatDuration * BeatsPerBar;
        m_Grid.m_GridDuration = RoundUp(kAkSampleRate * GridPeriod * kSecondsPerMillisecond);
        m_Grid.m_GridOffset = RoundUp(kAkSampleRate * GridOffset * kSecondsPerMillisecond);
    }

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

const AkMusicGrid& CAkMusicNode::GetGrid(void) const noexcept
{
    const auto* Parent = !m_bHasOwnGrid ? dynamic_cast<const CAkMusicNode*>(GetParent()) : nullptr;

    return Parent != nullptr ? Parent->GetGrid() : m_Grid;
}

// ---- Rules -----------------------------------------------------------------------------------------------------------------------

/** @brief The lists are sorted, as retail's search needs them, and "any" is their first number. */
static bool Names(const std::vector<int32_t>& Ids, uint32_t Id) noexcept
{
    return std::find(Ids.begin(), Ids.end(), static_cast<int32_t>(Id)) != Ids.end();
}

static bool NamesAny(const std::vector<int32_t>& Ids) noexcept
{
    return !Ids.empty() && Ids.front() == AkMusicTransitionRule::kAny;
}

const AkMusicTransitionRule& CAkMusicTransAware::FindRule(uint32_t SourceId, uint32_t TargetId) const noexcept
{
    const auto Fits = [SourceId, TargetId](const AkMusicTransitionRule& Rule)
    {
        return (NamesAny(Rule.m_SourceIds) || Names(Rule.m_SourceIds, SourceId)) &&
               (NamesAny(Rule.m_TargetIds) || Names(Rule.m_TargetIds, TargetId));
    };

    const auto Found = std::find_if(m_Rules.rbegin(), m_Rules.rend(), Fits);

    return Found != m_Rules.rend() ? *Found : m_Rules.front();
}

const AkMusicTransitionRule& CAkMusicTransAware::FindRule(uint32_t SourceId, const CAkParameterNodeBase* SourceNode, uint32_t TargetId,
                                                          const CAkParameterNodeBase* TargetNode) const noexcept
{
    // 0x140A31E10 (read): the segment itself, or what is above it as far as this container.
    const auto Means = [this](const std::vector<int32_t>& Ids, uint32_t Id, const CAkParameterNodeBase* Node)
    {
        bool IsNamed = NamesAny(Ids) || Names(Ids, Id);

        for (; !IsNamed && Node != nullptr && Node != this; Node = Node->GetParent())
        {
            IsNamed = Names(Ids, Node->GetId());
        }

        return IsNamed;
    };

    const auto Fits = [&](const AkMusicTransitionRule& Rule)
    { return Means(Rule.m_SourceIds, SourceId, SourceNode) && Means(Rule.m_TargetIds, TargetId, TargetNode); };

    const auto Found = std::find_if(m_Rules.rbegin(), m_Rules.rend(), Fits);

    return Found != m_Rules.rend() ? *Found : m_Rules.front();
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
        Rule.m_SyncType = static_cast<AkSyncType>(Record.Read<uint32_t>());
        Rule.m_SourceCueFilterHash = Record.Read<uint32_t>();
        Rule.m_bPlaysPostExit = Record.Read<uint8_t>() != 0;

        Rule.m_TargetFade = ReadFade(Record);
        Rule.m_TargetCueFilterHash = Record.Read<uint32_t>();
        Rule.m_JumpToId = Record.Read<uint32_t>();
        Rule.m_JumpToType = static_cast<AkJumpToType>(Record.Read<uint16_t>());
        Rule.m_EntryType = static_cast<AkEntryType>(Record.Read<uint16_t>());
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

    m_Rules.resize(std::max<size_t>(m_Rules.size(), 1));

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

        // Milliseconds: where the file's own start would lie, what is cut off there and, as a negative number, at its end.
        const double FileStart = Record.Read<double>();
        const double BeginTrim = Record.Read<double>();
        const double EndTrim = Record.Read<double>();
        const double SourceDuration = Record.Read<double>();

        Item.m_PlayAt = AkMillisecondsToFrames(FileStart + BeginTrim);
        Item.m_Duration = AkMillisecondsToFrames(SourceDuration + EndTrim - BeginTrim);
        Item.m_SourceDuration = AkMillisecondsToFrames(SourceDuration);
        Item.m_SourceStart = Item.m_SourceDuration > 0 ? AkMillisecondsToFrames(BeginTrim) % Item.m_SourceDuration : 0;
        Item.m_SourceStart += Item.m_SourceStart < 0 ? Item.m_SourceDuration : 0;
    }

    m_SubTrackCount = !m_Playlist.empty() ? Record.Read<uint32_t>() : 0;
    m_Automations.resize(Record.ReadCount<uint32_t>(3 * sizeof(uint32_t)));

    for (AkClipAutomation& Automation : m_Automations)
    {
        Automation.m_ClipIndex = Record.Read<uint32_t>();
        Automation.m_Type = static_cast<AkClipAutomationType>(Record.Read<uint32_t>());
        Automation.m_Points.resize(Record.ReadCount<uint32_t>(sizeof(AkRtpcPoint)));

        for (AkRtpcPoint& Point : Automation.m_Points)
        {
            Point = Record.Read<AkRtpcPoint>();
            Point.m_From = static_cast<float>(AkMillisecondsToFrames(double{ Point.m_From } * kAkMillisecondsPerSecond)); // from seconds
        }
    }

    if (!SetNodeBaseParams(Record, Index))
    {
        return false;
    }

    m_TrackType = Record.Read<uint8_t>();

    if (m_TrackType != 0)
    {
        capgras::NotBuilt(0x140A3C680, "music tracks that choose among their parts");
    }

    if (m_TrackType == kSwitchTrack)
    {
        Record.Skip(sizeof(uint8_t) + 2 * sizeof(uint32_t));
        Record.Skip(uint64_t{ Record.ReadCount<uint32_t>(sizeof(uint32_t)) } * sizeof(uint32_t));
        Record.Skip(kSwitchTransitionSize);
    }

    m_LookAhead = AkMillisecondsToFrames(Record.Read<int32_t>());

    return Record.IsAtEnd();
}

const AkClipAutomation* CAkMusicTrack::FindAutomation(uint32_t ClipIndex, AkClipAutomationType Type) const noexcept
{
    const auto IsIt = [ClipIndex, Type](const AkClipAutomation& Automation)
    { return Automation.m_ClipIndex == ClipIndex && Automation.m_Type == Type && !Automation.m_Points.empty(); };

    const auto Found = std::find_if(m_Automations.begin(), m_Automations.end(), IsIt);

    return Found != m_Automations.end() ? &*Found : nullptr;
}

const AkBankSourceData* CAkMusicTrack::FindSource(uint32_t SourceId) const noexcept
{
    const auto IsIt = [SourceId](const AkBankSourceData& Source) { return Source.m_SourceId == SourceId; };
    const auto Found = std::find_if(m_Sources.begin(), m_Sources.end(), IsIt);

    return Found != m_Sources.end() ? &*Found : nullptr;
}

int32_t CAkMusicTrack::GetLookAhead(const AkTrackSrcInfo& Clip, int32_t Position) const noexcept
{
    const AkBankSourceData* Source = FindSource(Clip.m_SourceId);
    const bool IsFromItsStart = Position <= Clip.m_PlayAt && Clip.m_SourceStart == 0;

    if (Source == nullptr || !Source->m_bStreamed || (Source->m_bIsPrefetched && IsFromItsStart))
    {
        return 0;
    }

    return m_LookAhead;
}

int32_t CAkMusicTrack::ComputeMinSrcLookAhead(int32_t Position) const noexcept
{
    int32_t LookAhead = 0;

    for (const AkTrackSrcInfo& Clip : m_Playlist)
    {
        LookAhead = std::max(LookAhead, GetLookAhead(Clip, Position) - std::max(Clip.m_PlayAt - Position, 0));
    }

    return LookAhead;
}

bool CAkMusicSegment::SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index)
{
    static constexpr size_t kMinMarkerSize = 2 * sizeof(uint32_t) + sizeof(double);

    if (!SetMusicNodeParams(Record, Index))
    {
        return false;
    }

    m_Duration = AkMillisecondsToFrames(Record.Read<double>());
    m_Markers.resize(Record.ReadCount<uint32_t>(kMinMarkerSize));

    for (AkMusicMarker& Marker : m_Markers)
    {
        Marker.m_Id = Record.Read<uint32_t>();
        Marker.m_Position = AkMillisecondsToFrames(Record.Read<double>());
        Record.Skip(Record.ReadCount<uint32_t>(1)); // its name
    }

    // Retail's code counts on an entry and an exit.
    static constexpr size_t kMinMarkerCount = 2;

    return Record.IsAtEnd() && m_Markers.size() >= kMinMarkerCount;
}

std::optional<int32_t> CAkMusicSegment::GetExitSyncPos(int32_t Position, AkSyncType Sync, uint32_t CueFilter,
                                                       bool SkipsEntry) const noexcept
{
    const int32_t End = GetActiveDuration();
    const int32_t Entry = GetPreEntryDuration();

    if (Position < 0 || Position > End)
    {
        return std::nullopt;
    }

    const int32_t First = SkipsEntry ? Position + 1 : Position;
    const auto OnGrid = [First, End](uint32_t Offset, uint32_t Period) -> std::optional<int32_t>
    {
        // Without a beat, a frame later.
        int64_t Next = Period != 0 ? int64_t{ Offset } : int64_t{ First } + 1;
        Next += Period != 0 && Next < First ? (First - Next + Period - 1) / Period * Period : 0;

        return Next <= End ? std::optional(static_cast<int32_t>(Next)) : std::nullopt;
    };

    const auto IsMeant = [CueFilter](const AkMusicMarker& Marker) { return CueFilter == 0 || Marker.m_Id == CueFilter; };

    switch (Sync)
    {
    case AkSyncType::Immediate:
        return Position;

    case AkSyncType::Grid:
        return OnGrid(GetGrid().m_GridOffset, GetGrid().m_GridDuration);

    case AkSyncType::Bar:
        return OnGrid(0, GetGrid().m_BarDuration);

    case AkSyncType::Beat:
        return OnGrid(0, GetGrid().m_BeatDuration);

    case AkSyncType::Cue:
    {
        const auto IsNext = [&](const AkMusicMarker& Marker) { return Marker.m_Position >= Entry + Position && IsMeant(Marker); };
        const auto Found = std::find_if(m_Markers.begin() + (SkipsEntry ? 1 : 0), m_Markers.end(), IsNext);

        return Found != m_Markers.end() ? Found->m_Position - Entry : End;
    }

    case AkSyncType::CustomCue:
    {
        const auto IsNext = [&](const AkMusicMarker& Marker) { return Marker.m_Position > Entry + Position && IsMeant(Marker); };
        const auto Found = std::find_if(m_Markers.begin() + 1, m_Markers.end() - 1, IsNext);

        return Found != m_Markers.end() - 1 ? std::optional(Found->m_Position - Entry) : std::nullopt;
    }

    case AkSyncType::EntryCue:
        return Position == 0 && !SkipsEntry ? std::optional(0) : std::nullopt;

    case AkSyncType::ExitCue:
        return End;
    }

    return std::nullopt;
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

uint32_t CAkMusicSwitchCntr::ResolveAudioNode(std::span<const uint32_t> Values) const noexcept
{
    if (Values.size() != m_Arguments.size() || m_Tree.empty())
    {
        return 0;
    }

    const AkDecisionTreeNode* Found = Resolve(m_Tree.front(), Values);

    return Found != nullptr ? Found->m_Target : 0;
}

const AkDecisionTreeNode* CAkMusicSwitchCntr::Resolve(const AkDecisionTreeNode& Parent, std::span<const uint32_t> Values) const noexcept
{
    static constexpr uint32_t kFirstChildMask = 0xFFFF;
    static constexpr uint32_t kChildCountShift = 16;

    if (Values.empty())
    {
        return &Parent;
    }

    const size_t First = Parent.m_Target & kFirstChildMask;
    const size_t Count = Parent.m_Target >> kChildCountShift;

    if (First + Count > m_Tree.size())
    {
        return nullptr;
    }

    const std::span<const AkDecisionTreeNode> Children(m_Tree.data() + First, Count);

    // 0 is the key for any value, and comes second.
    for (const uint32_t Key : { Values.front(), 0u })
    {
        const auto IsIt = [Key](const AkDecisionTreeNode& Node) { return Node.m_Key == Key; };
        const auto Child = std::find_if(Children.begin(), Children.end(), IsIt);
        const AkDecisionTreeNode* Found = Child != Children.end() ? Resolve(*Child, Values.subspan(1)) : nullptr;

        if (Found != nullptr)
        {
            return Found;
        }
    }

    return nullptr;
}
