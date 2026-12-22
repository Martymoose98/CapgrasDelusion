#include "wwise/CAkMusicSwitchCtx.h"

#include <algorithm>

#include "capgras/Log.h"

static constexpr uint8_t kStateGroup = 1; // CAkMusicSwitchCntr::Argument::m_GroupType

/** @brief The number of the name "None", which stands for a group that nobody has set. */
static constexpr uint32_t kNoneId = 748895195;

// ---- A segment's stretch of time -------------------------------------------------------------------------------------------------

int64_t CAkScheduleWindow::GetOffset(size_t FirstLevel) const noexcept
{
    int64_t Offset = 0;

    for (size_t Index = FirstLevel; Index < m_Levels.size(); ++Index)
    {
        Offset += m_Levels[Index].m_Item->m_Ctx->m_SyncTime;
    }

    return Offset;
}

int64_t CAkScheduleWindow::GetStart(size_t FirstLevel) const noexcept
{
    return GetOffset(FirstLevel) + std::max<int64_t>(m_Item->m_Time - m_pChain->GetEntryTime(), 0);
}

int32_t CAkScheduleWindow::ToPosition(int64_t Time) const noexcept
{
    return static_cast<int32_t>(Time - GetOffset() + m_pChain->GetEntryTime() - m_Item->m_Time);
}

int64_t CAkScheduleWindow::ToTime(int32_t Position) const noexcept
{
    return GetOffset() + Position + m_Item->m_Time - m_pChain->GetEntryTime();
}

const CAkMusicSegment* CAkScheduleWindow::GetSegment(void) const
{
    return m_Item->m_Segment ? &m_Item->m_Segment->GetSegment() : nullptr;
}

const CAkParameterNodeBase* CAkScheduleWindow::GetParentNode(void) const
{
    if (const CAkMusicSegment* Segment = GetSegment())
    {
        return Segment->GetParent();
    }

    // For silence it is the container that is silent.
    return m_pChain->GetNode() == nullptr && !m_Levels.empty() ? m_Levels.back().m_pCtx->GetNode() : m_pChain->GetNode();
}

std::optional<int64_t> CAkScheduleWindow::FindSyncPoint(int64_t Time, const AkMusicTransitionRule& Rule) const
{
    const int64_t Start = GetStart();
    int32_t Position = ToPosition(std::max(Time, Start));

    // Silence can be left at any time.
    if (const CAkMusicSegment* Segment = GetSegment())
    {
        const bool SkipsEntry = Rule.m_EntryType != AkEntryType::SameTime;
        const std::optional<int32_t> Found = Segment->GetExitSyncPos(Position, Rule.m_SyncType, Rule.m_SourceCueFilterHash, SkipsEntry);

        if (!Found)
        {
            return std::nullopt;
        }

        Position = *Found;
    }

    const int64_t Sync = ToTime(Position);

    return m_bIsLast || Sync <= Start + m_Duration ? std::optional(Sync) : std::nullopt;
}

void CAkScheduleWindow::GoOn(void)
{
    m_Depth = 0;
    m_Levels.front().m_pCtx->FindNextWindow(*this);
}

void CAkMusicSwitchCtx::FindNextWindow(CAkScheduleWindow& Window)
{
    const size_t Level = Window.m_Depth;
    ++Window.m_Depth;

    if (Window.m_Levels.size() <= Level)
    {
        Window.m_Levels.push_back({ this, m_Active });
    }

    Window.m_Levels[Level].m_Item->m_Ctx->FindNextWindow(Window);

    // What comes after it cuts it short, or takes its place.
    while (std::next(Window.m_Levels[Level].m_Item) != m_Items.end())
    {
        const auto Next = std::next(Window.m_Levels[Level].m_Item);
        const int64_t End = Next->m_Ctx->m_SyncTime;

        if (Window.m_pChain != nullptr && Window.GetStart(Level) < End)
        {
            const int64_t Rest = End - Window.GetStart(Level);

            if (Window.m_bIsLast || Window.m_Duration > Rest)
            {
                Window.m_Duration = Rest;
                Window.m_bIsLast = false;
            }

            break;
        }

        Window.m_Levels.resize(Level + 1);
        Window.m_Levels[Level].m_Item = Next;
        Window.m_pChain = nullptr;
        Next->m_Ctx->FindNextWindow(Window);
    }

    --Window.m_Depth;
}

// ---- What is chosen --------------------------------------------------------------------------------------------------------------

uint32_t CAkMusicSwitchCtx::Resolve(void) const noexcept
{
    return m_Switch.ResolveAudioNode(m_Values);
}

std::unique_ptr<CAkMatrixAwareCtx> CAkMusicSwitchCtx::CreateDestinationContext(uint32_t TargetId)
{
    std::unique_ptr<CAkMatrixAwareCtx> Ctx = CreateMusicContext(m_Sequencer, this, TargetId);

    return Ctx ? std::move(Ctx) : std::make_unique<CAkNothingCtx>(m_Sequencer, this);
}

bool CAkMusicSwitchCtx::Init(void)
{
    const AkGameObjectId ObjectId = m_Sequencer.m_Params.m_Cause.GetObjectId();

    for (const CAkMusicSwitchCntr::Argument& Argument : m_Switch.GetArguments())
    {
        const uint32_t Value = m_Sequencer.m_Host.GetGroupValue(Argument.m_GroupType == kStateGroup, Argument.m_GroupId, ObjectId);
        m_Values.push_back(Value != 0 ? Value : kNoneId);
    }

    m_Items.emplace_back().m_Ctx = CreateDestinationContext(m_pParent != nullptr ? Resolve() : 0);
    m_Active = m_Items.begin();

    AkMusicSeek Start;
    int32_t LookAhead = 0;

    if (Cue(nullptr, Start, LookAhead, false) == CueResult::Failed)
    {
        return false;
    }

    if (m_pParent == nullptr)
    {
        ScheduleSwitchTransition();
    }

    return true;
}

void CAkMusicSwitchCtx::OnPlayed(void)
{
    m_Items.front().m_Ctx->m_SyncTime = 0;
    m_Items.front().m_Ctx->Play({});
}

bool CAkMusicSwitchCtx::IsChanging(void) const noexcept
{
    const auto* Parent = static_cast<const CAkMusicSwitchCtx*>(GetParent()); // only switch containers have such children

    return (m_Active != m_Items.end() && std::next(m_Active) != m_Items.end()) || (Parent != nullptr && Parent->IsChanging());
}

void CAkMusicSwitchCtx::OnGroupChanged(bool IsState, uint32_t GroupId, uint32_t Value)
{
    const uint32_t NewValue = Value != 0 ? Value : kNoneId;
    bool HasChanged = false;

    for (size_t Index = 0; Index < m_Values.size(); ++Index)
    {
        const CAkMusicSwitchCntr::Argument& Argument = m_Switch.GetArguments()[Index];

        if (Argument.m_GroupId == GroupId && (Argument.m_GroupType == kStateGroup) == IsState && m_Values[Index] != NewValue)
        {
            m_Values[Index] = NewValue;
            HasChanged = true;
        }
    }

    if (HasChanged)
    {
        const auto* Parent = static_cast<const CAkMusicSwitchCtx*>(GetParent());
        m_bHasDelayedChange = Parent != nullptr && Parent->IsChanging();

        if (!m_bHasDelayedChange)
        {
            ScheduleSwitchTransition();
            PropagateDelayedSwitchChange();
        }
    }

    for (const AkSwitchItem& Item : m_Items)
    {
        Item.m_Ctx->OnGroupChanged(IsState, GroupId, Value);
    }
}

void CAkMusicSwitchCtx::OnParentSettled(void)
{
    if (!CanStillPlay())
    {
        return;
    }

    if (m_bHasDelayedChange)
    {
        m_bHasDelayedChange = false;
        ScheduleSwitchTransition();
    }

    PropagateDelayedSwitchChange();
}

void CAkMusicSwitchCtx::PropagateDelayedSwitchChange(void)
{
    if (!IsChanging())
    {
        for (const AkSwitchItem& Item : m_Items)
        {
            Item.m_Ctx->OnParentSettled();
        }
    }
}

// ---- From one choice to the next -------------------------------------------------------------------------------------------------

/** @brief The number of what a context plays, 0 for silence. */
static uint32_t GetNodeId(const CAkMatrixAwareCtx& Ctx) noexcept
{
    return Ctx.GetNode() != nullptr ? Ctx.GetNode()->GetId() : 0;
}

void CAkMusicSwitchCtx::KeepPlaying(AkSwitchItem& Item, int64_t MaxFrames)
{
    if (Item.m_bHasStop && !Item.m_bStops)
    {
        const int64_t Faded = std::clamp<int64_t>(GetNow() - Item.m_StopTime, 0, MaxFrames);
        Item.m_Ctx->Play({ AkFramesToMilliseconds(Faded), Item.m_StopFade.m_Curve, 0 });
    }

    Item.m_bStops = false;
    Item.m_bHasStop = false;
    Item.m_CutOff.reset();
}

void CAkMusicSwitchCtx::ScheduleSwitchTransition(void)
{
    if (!CanStillPlay())
    {
        return;
    }

    const uint32_t TargetId = Resolve();
    std::unique_ptr<CAkMatrixAwareCtx> Next = CreateDestinationContext(TargetId);

    // What has not begun yet makes room, unless what is before it cannot go on.
    auto Last = m_Active;

    for (auto Item = std::next(Last); Item != m_Items.end(); ++Item)
    {
        Last = !std::prev(Item)->m_Ctx->CanGoOn() || Item->m_Ctx->IsPlaying() ? Item : Last;
    }

    RemoveAfter(Last);

    const bool IsThereAlready = m_Switch.ContinuesPlayback() && GetNodeId(*Last->m_Ctx) == TargetId;

    if ((IsThereAlready || !Last->m_Ctx->CanGoOn() || !FindTransition(Next)) && Last->m_Ctx->CanGoOn())
    {
        KeepPlaying(*Last, INT64_MAX);
    }
}

bool CAkMusicSwitchCtx::FindTransition(std::unique_ptr<CAkMatrixAwareCtx>& Next)
{
    static constexpr uint32_t kMaxTries = 64; // retail's own; after that it takes the rule that changes at once

    CAkScheduleWindow Window;
    Window.m_Levels.push_back({ this, std::prev(m_Items.end()) });
    Window.GoOn();

    const int64_t Now = GetNow();
    const AkMusicTransitionRule* Rule = nullptr;
    const AkMusicTransitionRule Panic;
    AkMusicSeek Seek;

    for (uint32_t Try = 0; Window.m_pChain != nullptr && Try <= 2 * kMaxTries; ++Try)
    {
        // The rule depends on the segments, and those can be others after every step.
        CAkScheduleWindow Target;
        Target.m_bIsNew = true;
        Next->FindNextWindow(Target);

        if (Target.m_pChain == nullptr)
        {
            return false;
        }

        const auto GetId = [](const CAkMusicSegment* Segment) { return Segment != nullptr ? Segment->GetId() : 0; };
        const AkMusicTransitionRule& Found =
            Try < kMaxTries ? m_Switch.FindRule(GetId(Window.GetSegment()), Window.GetParentNode(), GetId(Target.GetSegment()),
                                                Target.GetParentNode())
                            : Panic;

        if (&Found != Rule)
        {
            Rule = &Found;
            Seek = {};
            Seek.m_PlaylistItemId = Found.m_JumpToType == AkJumpToType::Item ? Found.m_JumpToId : 0;

            if (Found.m_TransitionSegmentId != 0)
            {
                capgras::NotBuilt(0x140A41280, "a segment that leads from one piece of music to the next");
            }

            if (Found.m_JumpToType != AkJumpToType::Start && Found.m_JumpToType != AkJumpToType::Item)
            {
                capgras::NotBuilt(0x140A3FA30, "music that is entered where it was left");
            }
        }

        int32_t LookAhead = 0;
        const CueResult Result = Next->Cue(Rule, Seek, LookAhead, false);

        if (Result == CueResult::Failed)
        {
            return false;
        }

        if (Result == CueResult::Again)
        {
            continue;
        }

        // No sooner than the new one can be there, and than the old one can be faded out.
        std::optional<int64_t> Sync = Window.FindSyncPoint(Now + std::max(LookAhead, Rule->m_SourceFade.GetLeadTime()), *Rule);

        for (uint32_t Step = 0; Sync && Rule->m_EntryType == AkEntryType::SameTime && Window.GetSegment() != nullptr; ++Step)
        {
            // Entered further in, the new one can need more time, for its fade or for the disk.
            Seek = { Window.ToPosition(*Sync), 0 };
            Next->Cue(Rule, Seek, LookAhead, true);

            if (LookAhead <= *Sync - Now || Step == kMaxTries)
            {
                break;
            }

            Sync = Window.FindSyncPoint(Now + LookAhead, *Rule);
        }

        if (!Sync)
        {
            Rule = nullptr;
            Window.GoOn();
            continue;
        }

        AppendTransition(*Rule, Window, std::move(Next), *Sync, LookAhead);

        return true;
    }

    return false;
}

void CAkMusicSwitchCtx::AppendTransition(const AkMusicTransitionRule& Rule, const CAkScheduleWindow& Window,
                                         std::unique_ptr<CAkMatrixAwareCtx> Next, int64_t SyncTime, int32_t LookAhead)
{
    AkSwitchItem& Old = m_Items.back();
    KeepPlaying(Old, SyncTime - GetNow());

    const CAkMusicSegment* Segment = Window.GetSegment();
    const bool IsFaded = Rule.m_SourceFade.m_TransitionTime > 0 && Segment != nullptr;
    Old.m_StopTime = SyncTime;

    if (IsFaded)
    {
        Old.m_StopTime -= Rule.m_SourceFade.GetLeadTime();
    }
    else if (Rule.m_bPlaysPostExit && Segment != nullptr && Window.ToPosition(SyncTime) == Segment->GetActiveDuration())
    {
        Old.m_StopTime += Segment->GetPostExitDuration();
    }

    Old.m_bStops = true;
    Old.m_bHasStop = true;
    Old.m_StopFade = { Rule.m_SourceFade.m_TransitionTime, Rule.m_SourceFade.m_Curve, 0 };

    // An old one that is heard beyond the change goes on with its playlist until it is silent.
    if (!IsFaded || Rule.m_SourceFade.m_Offset <= 0)
    {
        Old.m_CutOff = SyncTime;
    }

    if (Segment != nullptr && Window.m_Item->m_StopFade.m_TransitionTime == 0)
    {
        // 0x140A30020: whether the last segment is heard behind its exit is for this rule to say.
        Window.m_Item->m_StopTime = Segment->GetActiveDuration() + (Rule.m_bPlaysPostExit ? Segment->GetPostExitDuration() : 0);
    }

    Next->m_SyncTime = SyncTime;

    AkSwitchItem& New = m_Items.emplace_back();
    New.m_PlayTime = SyncTime - LookAhead;
    New.m_PlayFade = Next->GetNode() != nullptr ? Rule.m_TargetFade : AkMusicFade();
    New.m_PlayFade.m_Offset += New.m_PlayFade.m_TransitionTime > 0 ? LookAhead : 0;
    New.m_bPlays = true;
    New.m_Ctx = std::move(Next);
}

// ---- While it plays --------------------------------------------------------------------------------------------------------------

CAkMatrixAwareCtx::CueResult CAkMusicSwitchCtx::Cue(const AkMusicTransitionRule* Rule, AkMusicSeek& Seek, int32_t& LookAhead,
                                                    bool IsWrapped)
{
    return m_Items.front().m_Ctx->Cue(Rule, Seek, LookAhead, IsWrapped);
}

bool CAkMusicSwitchCtx::CanGoOn(void) const noexcept
{
    return CanStillPlay() && !m_Items.empty() && m_Items.back().m_Ctx->CanGoOn();
}

void CAkMusicSwitchCtx::VisitChildren(const std::function<void(CAkMusicCtx&)>& Visit)
{
    for (const AkSwitchItem& Item : m_Items)
    {
        Visit(*Item.m_Ctx);
    }
}

void CAkMusicSwitchCtx::Process(int64_t Time, uint32_t FrameCount, std::optional<int64_t> CutOff)
{
    const uint32_t Frames = LimitFrames(FrameCount);
    const int64_t Start = Time - m_SyncTime;
    const int64_t End = Start + Frames;
    const auto IsNow = [Start, End](int64_t When) { return When >= Start && When < End; };

    if (CutOff)
    {
        *CutOff -= m_SyncTime;
    }

    for (auto Item = m_Items.begin(); Item != m_Items.end();)
    {
        CAkMatrixAwareCtx& Ctx = *Item->m_Ctx;

        if (IsNow(Ctx.m_SyncTime))
        {
            m_Active = Item;
            PropagateDelayedSwitchChange();
        }

        if (Item->m_bPlays && IsNow(Item->m_PlayTime))
        {
            Ctx.Play(Item->m_PlayFade);
            Item->m_bPlays = false;
        }

        if (Item->m_bStops && IsNow(Item->m_StopTime))
        {
            Ctx.Stop(Item->m_StopFade, static_cast<uint32_t>(Item->m_StopTime - Start));
            Item->m_bStops = false;
        }

        if (Ctx.IsPlaying())
        {
            const std::optional<int64_t> First = CutOff && Item->m_CutOff ? std::min(*CutOff, *Item->m_CutOff)
                                                 : CutOff                 ? CutOff
                                                                          : Item->m_CutOff;
            Ctx.Process(Start, Frames, First);
        }

        const bool IsNeeded = Item == m_Active || Item->m_bPlays || Item->m_bStops || Ctx.IsPlaying();
        Item = IsNeeded ? std::next(Item) : m_Items.erase(Item);
    }
}
