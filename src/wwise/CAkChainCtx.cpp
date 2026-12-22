#include "wwise/CAkChainCtx.h"

#include <algorithm>
#include <limits>

#include "capgras/Log.h"
#include "wwise/CAkMusicSwitchCtx.h"

// ---- One segment -----------------------------------------------------------------------------------------------------------------

int32_t CAkScheduledItem::Prepare(int32_t EntryPosition, int32_t PlayPosition)
{
    const int32_t LookAhead = m_Segment ? EntryPosition - PlayPosition + m_Segment->Prepare(PlayPosition) : 0;
    m_PlayTime = EntryPosition - LookAhead;
    m_PlayFade = {};
    m_bPlays = true;

    return LookAhead;
}

void CAkScheduledItem::SetStop(int32_t Milliseconds, AkCurveInterpolation Curve, int32_t StopTime) noexcept
{
    m_StopFade = { Milliseconds, Curve, 0 };
    m_StopTime = std::max(StopTime, m_PlayTime);
    m_StopFade.m_TransitionTime -= AkFramesToMilliseconds(m_StopTime - StopTime);
    m_bStops = true;
}

void CAkScheduledItem::Process(int64_t Time, uint32_t FrameCount, bool IsHeld)
{
    if (!m_Segment)
    {
        return;
    }

    const int64_t Position = Time - m_Time;
    const int64_t End = Position + FrameCount;

    if (m_bPlays)
    {
        if (m_PlayTime >= Position && m_PlayTime < End)
        {
            m_bPlays = false;
            m_bIsHeld = IsHeld;

            if (!IsHeld)
            {
                m_Segment->Play(m_PlayFade);
            }
        }
    }
    else if (IsHeld && m_Segment->IsPlaying() && !m_bIsHeld)
    {
        // 0x140A31780: it has begun before its entry, and now goes back the way it came.
        const int64_t Heard = std::max<int64_t>(Position - m_Segment->GetStartPosition(), 0);
        m_Segment->Stop({ AkFramesToMilliseconds(Heard), AkCurveInterpolation::Linear, 0 }, CAkMusicCtx::kWholeTick);
        m_bIsHeld = true;
    }

    if (m_bStops && m_StopTime >= Position && m_StopTime < End)
    {
        m_Segment->Stop(m_StopFade, static_cast<uint32_t>(m_StopTime - Position));
        m_bStops = false;
    }

    if (m_Segment->IsPlaying())
    {
        m_Segment->Process(static_cast<int32_t>(Position), FrameCount);
    }
}

// ---- A row of segments -----------------------------------------------------------------------------------------------------------

void CAkChainCtx::VisitChildren(const std::function<void(CAkMusicCtx&)>& Visit)
{
    for (const CAkScheduledItem& Item : m_Items)
    {
        if (Item.m_Segment)
        {
            Visit(*Item.m_Segment);
        }
    }
}

void CAkChainCtx::EndTick(void)
{
    CAkMatrixAwareCtx::EndTick();

    for (CAkScheduledItem& Item : m_Items)
    {
        if (Item.m_Segment && Item.m_Segment->IsOver())
        {
            Item.m_Segment.reset();
        }
    }
}

bool CAkChainCtx::CanGoOn(void) const noexcept
{
    return CanStillPlay() && std::none_of(m_Items.begin(), m_Items.end(), [](const CAkScheduledItem& Item) { return Item.m_bIsHeld; });
}

CAkScheduledItem& CAkChainCtx::Append(int64_t Time, std::unique_ptr<CAkSegmentCtx> Segment)
{
    CAkScheduledItem& Item = m_Items.emplace_back();
    Item.m_Time = Time;
    Item.m_Segment = std::move(Segment);

    return Item;
}

void CAkChainCtx::UpdateChainLength(int64_t Time)
{
    static constexpr uint32_t kSegmentsAhead = 3;
    static constexpr uint32_t kMaxNew = 64; // retail's own guard against playlists without a length
    uint32_t AheadCount = 0;
    uint32_t NewCount = 0;

    for (auto Item = m_Items.begin(); AheadCount < kSegmentsAhead; ++Item)
    {
        if (Item == m_Items.end())
        {
            if (++NewCount > kMaxNew || !ScheduleMore())
            {
                return;
            }

            Item = std::prev(m_Items.end());
        }

        AheadCount += Item->m_Time >= Time ? 1 : 0;
    }
}

/**
 * @brief When a segment is heard for the first time, against its entry or the place where it is entered.
 * @param Position where it is entered
 */
static int32_t GetPlayPosition(const AkMusicTransitionRule& Rule, const CAkMusicSegment& Segment, int32_t Position) noexcept
{
    const bool HasPreEntry = Rule.m_bPlaysPreEntry && Position == 0 && Rule.m_EntryType != AkEntryType::SameTime;

    if (Rule.m_TargetFade.m_TransitionTime <= 0)
    {
        return HasPreEntry ? Position - Segment.GetPreEntryDuration() : Position;
    }

    const int32_t FadeStart = Position + Rule.m_TargetFade.m_Offset;

    return HasPreEntry ? FadeStart : std::max(FadeStart, 0);
}

/** @brief 0x140A37B90: the entry itself, or as far in as was asked for. */
static void CheckEntryType(const AkMusicTransitionRule& Rule)
{
    if (Rule.m_EntryType != AkEntryType::EntryCue && Rule.m_EntryType != AkEntryType::SameTime)
    {
        capgras::NotBuilt(0x140A38260, "music that is entered at a cue");
    }
}

CAkMatrixAwareCtx::CueResult CAkChainCtx::Cue(const AkMusicTransitionRule* Rule, AkMusicSeek& Seek, int32_t& LookAhead, bool IsWrapped)
{
    if (Seek.m_PlaylistItemId != 0)
    {
        const uint32_t ItemId = std::exchange(Seek.m_PlaylistItemId, 0);

        return JumpTo(ItemId) ? CueResult::Again : CueResult::Failed;
    }

    CAkScheduledItem& Item = m_Items.front();
    int32_t Entry = 0;
    int32_t PlayPosition = 0;

    if (Rule == nullptr)
    {
        // A place before the entry belongs to what is heard before it.
        PlayPosition = std::exchange(Seek.m_Position, 0);
        Entry = std::max(PlayPosition, 0);
    }
    else if (Item.m_Segment)
    {
        const CAkMusicSegment& Segment = Item.m_Segment->GetSegment();
        const int32_t Duration = Segment.GetActiveDuration();
        CheckEntryType(*Rule);

        int32_t Wanted = Seek.m_Position;

        if (IsWrapped)
        {
            Wanted = Duration != 0 ? Wanted % Duration : 0;
        }

        Entry = std::min(Wanted, Duration);
        Seek.m_Position = Wanted - Entry;

        if (Entry >= Duration && Entry != 0)
        {
            // Behind its end: the next one has what is left.
            m_Items.pop_front();
            UpdateChainLength(Entry);

            return !m_Items.empty() && m_Items.front().m_Segment ? CueResult::Again : CueResult::Failed;
        }

        PlayPosition = GetPlayPosition(*Rule, Segment, Entry);
    }
    else
    {
        Seek.m_Position = 0;
    }

    LookAhead = Item.Prepare(Entry, PlayPosition);
    m_EntryTime = Item.m_Time + Entry;
    UpdateChainLength(m_EntryTime);

    // What comes next can have to begin even earlier.
    for (auto Next = std::next(m_Items.begin()); Next != m_Items.end(); ++Next)
    {
        LookAhead = std::max(LookAhead, static_cast<int32_t>(m_EntryTime - Next->m_Time - Next->m_PlayTime));
    }

    return CueResult::Done;
}

void CAkChainCtx::Process(int64_t Time, uint32_t FrameCount, std::optional<int64_t> CutOff)
{
    const uint32_t Frames = LimitFrames(FrameCount);
    const int64_t RowTime = Time - m_SyncTime + m_EntryTime;
    UpdateChainLength(RowTime);

    for (CAkScheduledItem& Item : m_Items)
    {
        Item.Process(RowTime, Frames, CutOff && Item.m_Time >= *CutOff - m_SyncTime + m_EntryTime);
    }

    while (m_Items.size() > 1 && !m_Items.front().m_Segment && RowTime > std::next(m_Items.begin())->m_Time)
    {
        m_Items.pop_front();
    }
}

void CAkChainCtx::FindNextWindow(CAkScheduleWindow& Window)
{
    if (Window.m_pChain != nullptr)
    {
        ++Window.m_Item;

        if (Window.m_Item == m_Items.end())
        {
            Window.m_pChain = nullptr;
            return;
        }
    }
    else
    {
        Window.m_pChain = this;
        Window.m_Item = m_Items.begin();
        const int64_t Now = GetNow() + m_EntryTime;

        while (!Window.m_bIsNew && std::next(Window.m_Item) != m_Items.end() && std::next(Window.m_Item)->m_Time < Now)
        {
            ++Window.m_Item;
        }
    }

    // Until the next one is entered; retail does not count what lies before its own entry.
    const auto GetStart = [this](const CAkScheduledItem& Item) { return std::max<int64_t>(Item.m_Time - m_EntryTime, 0); };
    const bool HasNext = std::next(Window.m_Item) != m_Items.end() || ScheduleMore();
    Window.m_Duration = HasNext ? GetStart(*std::next(Window.m_Item)) - GetStart(*Window.m_Item) : 0;
    Window.m_bIsLast = !HasNext;
}

// ---- A segment by itself ---------------------------------------------------------------------------------------------------------

bool CAkSequencableSegmentCtx::Init(void)
{
    CAkScheduledItem& Item = Append(0, std::make_unique<CAkSegmentCtx>(m_Sequencer, this, m_Segment));
    AkMusicSeek Start;
    int32_t LookAhead = 0;

    if (Cue(nullptr, Start, LookAhead, false) != CueResult::Done)
    {
        return false;
    }

    m_SyncTime = LookAhead;
    Item.SetStop(0, AkCurveInterpolation::Linear, m_Segment.GetActiveDuration() + m_Segment.GetPostExitDuration());
    Append(m_Segment.GetActiveDuration(), nullptr);

    return true;
}

// ---- The order of a playlist -----------------------------------------------------------------------------------------------------

AkRSIterator::AkRSIterator(const std::vector<AkMusicRanSeqPlaylistItem>& Items) : m_Items(Items), m_Children(Items.size())
{
    ReadChildren(0);
}

/** @brief The playlist is written down from the top: a group's children follow it, each with its own. */
size_t AkRSIterator::ReadChildren(size_t Index)
{
    if (Index >= m_Items.size())
    {
        return Index;
    }

    if (m_Items[Index].m_ChildCount != 0 && m_Items[Index].m_Order != 0)
    {
        capgras::NotBuilt(0x140A3E520, "music playlists in random order or one step at a time");
    }

    size_t Next = Index + 1;

    for (uint32_t Child = 0; Child < m_Items[Index].m_ChildCount && Next < m_Items.size(); ++Child)
    {
        m_Children[Index].push_back(Next);
        Next = ReadChildren(Next);
    }

    return Next;
}

void AkRSIterator::Push(size_t Item)
{
    m_Levels.push_back({ Item, 0, static_cast<uint32_t>(std::max<int16_t>(m_Items[Item].m_LoopCount, 0)) });
}

const AkMusicRanSeqPlaylistItem* AkRSIterator::Get(void) const noexcept
{
    return !m_Levels.empty() ? &m_Items[m_Levels.back().m_Item] : nullptr;
}

void AkRSIterator::Descend(void)
{
    // A group without anything to play in it would be gone round forever.
    static constexpr uint32_t kMaxSteps = 1000;

    for (uint32_t Step = 0; !m_Levels.empty(); ++Step)
    {
        Level& Top = m_Levels.back();
        const std::vector<size_t>& Children = m_Children[Top.m_Item];

        if (Children.empty() && m_Items[Top.m_Item].m_SegmentId != 0)
        {
            return;
        }

        if (Top.m_NextChild < Children.size())
        {
            Push(Children[Top.m_NextChild++]); // Top is not to be used after this
        }
        else if (Top.m_RoundsLeft != 1 && Step < kMaxSteps)
        {
            Top.m_RoundsLeft -= Top.m_RoundsLeft != 0 ? 1 : 0;
            Top.m_NextChild = 0;
        }
        else
        {
            m_Levels.pop_back();
        }
    }
}

void AkRSIterator::Start(void)
{
    m_Levels.clear();

    if (!m_Items.empty())
    {
        Push(0);
        Descend();
    }
}

void AkRSIterator::JumpNext(void)
{
    if (m_Levels.empty())
    {
        return;
    }

    // The same piece again, or back to its group.
    if (m_Levels.back().m_RoundsLeft == 1)
    {
        m_Levels.pop_back();
        Descend();
    }
    else
    {
        m_Levels.back().m_RoundsLeft -= m_Levels.back().m_RoundsLeft != 0 ? 1 : 0;
    }
}

bool AkRSIterator::FindPath(size_t Item, uint32_t PlaylistItemId, std::vector<size_t>& Path) const
{
    if (Item >= m_Items.size())
    {
        return false;
    }

    Path.push_back(Item);

    if (m_Items[Item].m_PlaylistItemId == PlaylistItemId)
    {
        return true;
    }

    for (const size_t Child : m_Children[Item])
    {
        if (FindPath(Child, PlaylistItemId, Path))
        {
            return true;
        }
    }

    Path.pop_back();

    return false;
}

bool AkRSIterator::JumpTo(uint32_t PlaylistItemId)
{
    std::vector<size_t> Path;

    if (!FindPath(0, PlaylistItemId, Path))
    {
        return false;
    }

    m_Levels.clear();

    for (const size_t Item : Path)
    {
        if (!m_Levels.empty())
        {
            // The group goes on behind the piece that was jumped to.
            const std::vector<size_t>& Siblings = m_Children[m_Levels.back().m_Item];
            const auto Place = std::find(Siblings.begin(), Siblings.end(), Item);
            m_Levels.back().m_NextChild = static_cast<size_t>(Place - Siblings.begin()) + 1;
        }

        Push(Item);
    }

    Descend();

    return !m_Levels.empty();
}

// ---- A playlist ------------------------------------------------------------------------------------------------------------------

bool CAkSequenceCtx::Init(void)
{
    m_Iterator.Start();

    const AkMusicRanSeqPlaylistItem* First = m_Iterator.Get();
    const bool HasPreEntry = m_Playlist.FindRule(0, First != nullptr ? First->m_SegmentId : 0).m_bPlaysPreEntry;
    const CAkScheduledItem* Item = ScheduleNextSegment();

    if (Item == nullptr || !Item->m_Segment)
    {
        return false;
    }

    AkMusicSeek Start;
    Start.m_Position = HasPreEntry ? -Item->m_Segment->GetSegment().GetPreEntryDuration() : 0;
    int32_t LookAhead = 0;
    const CueResult Result = Cue(nullptr, Start, LookAhead, false);
    m_SyncTime = LookAhead;

    return Result == CueResult::Done;
}

bool CAkSequenceCtx::ScheduleMore(void)
{
    return m_bHasNext && ScheduleNextSegment() != nullptr;
}

bool CAkSequenceCtx::JumpTo(uint32_t PlaylistItemId)
{
    m_Items.clear();

    if (!m_Iterator.JumpTo(PlaylistItemId))
    {
        capgras::Log("the music's playlist %08X has no piece %08X", m_Playlist.GetId(), PlaylistItemId);
        return false;
    }

    m_bHasNext = true;
    const CAkScheduledItem* Item = ScheduleNextSegment();

    return Item != nullptr && Item->m_Segment;
}

const CAkScheduledItem* CAkSequenceCtx::ScheduleNextSegment(void)
{
    if (!CanStillPlay() || !m_bHasNext)
    {
        return nullptr;
    }

    const AkMusicRanSeqPlaylistItem* Next = m_Iterator.Get();
    const uint32_t NextId = Next != nullptr ? Next->m_SegmentId : 0;
    m_bHasNext = Next != nullptr;
    m_Iterator.JumpNext();

    CAkScheduledItem* Previous = !m_Items.empty() ? &m_Items.back() : nullptr;

    if (Previous != nullptr && !Previous->m_Segment)
    {
        return nullptr;
    }

    const AkMusicTransitionRule& Rule = m_Playlist.FindRule(Previous != nullptr ? Previous->m_Segment->GetSegment().GetId() : 0, NextId);

    if (Rule.m_TransitionSegmentId != 0)
    {
        capgras::NotBuilt(0x140A3FBF0, "a segment that leads from one piece of a playlist to the next");
    }

    return &AppendItem(Rule, Previous, NextId);
}

CAkScheduledItem& CAkSequenceCtx::AppendItem(const AkMusicTransitionRule& Rule, CAkScheduledItem* Previous, uint32_t SegmentId)
{
    int64_t Time = 0;

    if (Previous != nullptr)
    {
        const CAkMusicSegment& Old = Previous->m_Segment->GetSegment();
        const int32_t Exit = Old.GetExitSyncPos(0, Rule.m_SyncType, Rule.m_SourceCueFilterHash, true).value_or(Old.GetActiveDuration());
        int32_t Milliseconds = Rule.m_SourceFade.m_TransitionTime;
        int32_t StopOffset = -Rule.m_SourceFade.GetLeadTime();

        if (StopOffset < -Exit)
        {
            StopOffset = -Exit;
            Milliseconds = AkFramesToMilliseconds(int64_t{ Rule.m_SourceFade.m_Offset } + Exit);
        }

        if (StopOffset == 0 && Milliseconds == 0 && Rule.m_bPlaysPostExit)
        {
            StopOffset = Old.GetPostExitDuration();
        }

        Previous->SetStop(Milliseconds, Rule.m_SourceFade.m_Curve, Old.GetActiveDuration() + StopOffset);
        Time = Previous->m_Time + Exit;
    }

    const auto* Segment = dynamic_cast<const CAkMusicSegment*>(SegmentId != 0 ? m_Sequencer.m_Host.FindMusicNode(SegmentId) : nullptr);
    m_bHasNext = m_bHasNext && Segment != nullptr;

    if (Segment == nullptr)
    {
        return Append(Time, nullptr);
    }

    CheckEntryType(Rule);

    CAkScheduledItem& Item = Append(Time, std::make_unique<CAkSegmentCtx>(m_Sequencer, this, *Segment));
    const int32_t LookAhead = Item.Prepare(0, GetPlayPosition(Rule, *Segment, 0));
    Item.m_PlayFade = Rule.m_TargetFade;
    Item.m_PlayFade.m_Offset += LookAhead;

    return Item;
}
