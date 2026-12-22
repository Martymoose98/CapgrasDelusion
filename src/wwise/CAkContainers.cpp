#include "wwise/CAkContainers.h"

#include <algorithm>

#include "capgras/Log.h"
#include "wwise/CAkAudioMgr.h"

/** @brief A whole number from 0 up to, but not reaching, Count. */
static int64_t ChooseBelow(int64_t Count) noexcept
{
    return Count > 0 ? static_cast<int64_t>(AkRandomBits() % static_cast<uint64_t>(Count)) : 0;
}

// ---- Which child comes next ------------------------------------------------------------------------------------------------------

uint16_t AkSequenceInfo::GetNext(uint16_t Count, bool TurnsBack, bool& IsRoundOver) noexcept
{
    IsRoundOver = false;

    if (m_bIsForward)
    {
        if (m_Position + 1 != Count)
        {
            ++m_Position;
        }
        else if (TurnsBack)
        {
            m_bIsForward = false;
            --m_Position;
        }
        else
        {
            m_Position = 0;
            IsRoundOver = true;
        }
    }
    else if (m_Position != 0)
    {
        --m_Position;
    }
    else
    {
        m_Position = 1;
        m_bIsForward = true;
        IsRoundOver = true;
    }

    return static_cast<uint16_t>(m_Position);
}

AkRandomInfo::AkRandomInfo(const std::vector<AkPlaylistItem>& Items)
    : m_pItems(&Items), m_Played(Items.size()), m_Blocked(Items.size()), m_RemainingItems(static_cast<int32_t>(Items.size())),
      m_LeftInRound(static_cast<int32_t>(Items.size()))
{
    for (const AkPlaylistItem& Item : Items)
    {
        m_TotalWeight += Item.m_Weight;
    }

    m_RemainingWeight = m_TotalWeight;
}

void AkRandomInfo::StartRound(bool IsShuffled)
{
    m_LeftInRound = static_cast<int32_t>(m_pItems->size());
    m_RemainingItems = m_LeftInRound - static_cast<int32_t>(m_Avoided.size());
    std::fill(m_Played.begin(), m_Played.end(), false);

    if (IsShuffled)
    {
        m_RemainingWeight = m_TotalWeight;

        for (const uint16_t Item : m_Avoided)
        {
            m_RemainingWeight -= GetWeight(Item);
        }
    }
}

uint16_t AkRandomInfo::Choose(bool IsShuffled, bool IsWeighted, uint16_t AvoidCount)
{
    const auto CanBeChosen = [this, IsShuffled, AvoidCount](uint16_t Item)
    { return IsShuffled ? !m_Played[Item] && !m_Blocked[Item] : AvoidCount == 0 || !m_Blocked[Item]; };

    const int64_t Drawn = ChooseBelow(IsWeighted ? m_RemainingWeight : m_RemainingItems);
    const auto Count = static_cast<uint16_t>(m_pItems->size());
    int64_t Reached = -1;
    uint16_t Next = 0;

    // Goes along the children until the number drawn is reached; the last one gone over is the one.
    while (Next < Count && Reached < Drawn)
    {
        Reached += CanBeChosen(Next) ? (IsWeighted ? GetWeight(Next) : 1) : 0;
        ++Next;
    }

    const auto Chosen = static_cast<uint16_t>(Next - 1);

    if (!m_Played[Chosen])
    {
        m_Played[Chosen] = true;
        --m_LeftInRound;
    }

    // A shuffled list never says the same twice in a row, even when it starts again.
    const uint16_t WantedCount = IsShuffled ? std::max<uint16_t>(AvoidCount, 1) : AvoidCount;

    if (WantedCount != 0)
    {
        Block(Chosen, WantedCount, IsShuffled);
    }

    return Chosen;
}

void AkRandomInfo::Block(uint16_t Item, uint16_t AvoidCount, bool IsShuffled)
{
    --m_RemainingItems;
    m_RemainingWeight -= GetWeight(Item);
    m_Avoided.push_back(Item);
    m_Blocked[Item] = true;

    if (m_Avoided.size() <= std::min<size_t>(AvoidCount, m_pItems->size() - 1))
    {
        return;
    }

    const uint16_t Oldest = m_Avoided.front();
    m_Avoided.pop_front();
    m_Blocked[Oldest] = false;

    if (!IsShuffled || !m_Played[Oldest])
    {
        ++m_RemainingItems;
        m_RemainingWeight += GetWeight(Oldest);
    }
}

// ---- Random and sequence containers ----------------------------------------------------------------------------------------------

bool CAkRanSeqCntr::SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index)
{
    if (!SetNodeBaseParams(Record, Index))
    {
        return false;
    }

    m_LoopCount = Record.Read<uint16_t>();
    m_LoopCountMinimum = Record.Read<uint16_t>();
    m_LoopCountMaximum = Record.Read<uint16_t>();
    m_TransitionTime = Record.Read<float>();
    Record.Skip(2 * sizeof(float)); // bounds of a random part of it; none in the game's banks
    m_AvoidRepeatCount = Record.Read<uint16_t>();
    m_Transition = Record.Read<Transition>();
    m_bIsShuffled = Record.Read<uint8_t>() != 0;
    m_Mode = Record.Read<Mode>();
    m_Flags = Record.Read<uint8_t>();
    ReadChildren(Record, Index);
    m_Playlist.resize(Record.ReadCount<uint16_t>(sizeof(AkPlaylistItem)));

    for (AkPlaylistItem& Item : m_Playlist)
    {
        Item = Record.Read<AkPlaylistItem>();
        m_bIsWeighted = m_bIsWeighted || Item.m_Weight != kUsualWeight;
    }

    if (m_LoopCount == 0)
    {
        m_LoopCountMinimum = 0;
        m_LoopCountMaximum = 0;
    }

    return Record.IsAtEnd();
}

CAkRanSeqCntr::Choice CAkRanSeqCntr::CreateMemory(void) const
{
    if (m_Mode == Mode::Sequence)
    {
        return AkSequenceInfo();
    }

    return AkRandomInfo(m_Playlist);
}

uint16_t CAkRanSeqCntr::ChooseIndex(Choice& Memory, bool& IsRoundOver) const
{
    if (std::holds_alternative<std::monostate>(Memory))
    {
        Memory = CreateMemory();
    }

    if (AkSequenceInfo* Sequence = std::get_if<AkSequenceInfo>(&Memory))
    {
        return Sequence->GetNext(static_cast<uint16_t>(m_Playlist.size()), (m_Flags & Flag_TurnsBack) != 0, IsRoundOver);
    }

    AkRandomInfo& Random = std::get<AkRandomInfo>(Memory);
    IsRoundOver = Random.IsRoundOver();

    if (IsRoundOver)
    {
        Random.StartRound(m_bIsShuffled);
    }

    return Random.Choose(m_bIsShuffled, m_bIsWeighted, m_AvoidRepeatCount);
}

std::optional<uint32_t> CAkRanSeqCntr::ChooseStep(AkGameObjectId ObjectId)
{
    if (m_Playlist.size() <= 1)
    {
        return !m_Playlist.empty() ? std::optional(m_Playlist.front().m_NodeId) : std::nullopt;
    }

    bool IsRoundOver = false;
    Choice& Memory = m_Memories[(m_Flags & Flag_IsGlobal) != 0 ? kAkInvalidGameObject : ObjectId];

    return m_Playlist[ChooseIndex(Memory, IsRoundOver)].m_NodeId;
}

std::optional<uint32_t> CAkRanSeqCntr::ChooseNext(Choice& Memory, int32_t& RoundsLeft) const
{
    if (m_Playlist.empty() || RoundsLeft == 0)
    {
        return std::nullopt;
    }

    if (m_Playlist.size() == 1)
    {
        RoundsLeft -= RoundsLeft > 0 ? 1 : 0;

        return m_Playlist.front().m_NodeId;
    }

    bool IsRoundOver = false;
    const uint16_t Chosen = ChooseIndex(Memory, IsRoundOver);

    if (IsRoundOver && RoundsLeft > 0 && --RoundsLeft == 0)
    {
        return std::nullopt;
    }

    return m_Playlist[Chosen].m_NodeId;
}

int32_t CAkRanSeqCntr::ChooseRoundCount(void) const noexcept
{
    if (m_LoopCount == 0)
    {
        return -1;
    }

    const auto Minimum = static_cast<int16_t>(m_LoopCountMinimum);
    const int32_t Range = static_cast<int16_t>(m_LoopCountMaximum) - Minimum;
    const int32_t Extra = Minimum + (Range != 0 ? static_cast<int32_t>(AkRandom() * Range + 0.5) : 0);

    return std::max(m_LoopCount + Extra, 1);
}

bool CAkRanSeqCntr::PlayInternal(CAkAudioMgr& Engine, const AkPlayParams& Params)
{
    if ((m_Flags & Flag_IsContinuous) == 0)
    {
        const std::optional<uint32_t> ChildId = ChooseStep(Params.m_Cause.GetObjectId());

        return ChildId && Engine.PlayNode({ *ChildId, false }, Params);
    }

    if (m_Transition == Transition::SampleAccurate || m_Transition == Transition::TriggerRate)
    {
        capgras::NotBuilt(0x1409C3BF0, "sounds of a continuous container that follow on the sample or at a fixed rate");
    }

    if (Params.m_Continuation)
    {
        Params.m_Continuation->AddUser();
    }

    const bool HasStarted = std::make_shared<CAkContinuation>(*this, Params)->PlayNext(Engine);

    if (Params.m_Continuation && !HasStarted)
    {
        Params.m_Continuation->RemoveUser();
    }

    return HasStarted;
}

// ---- Switch and blend containers -------------------------------------------------------------------------------------------------

bool CAkSwitchCntr::SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index)
{
    static constexpr size_t kMinCaseSize = 2 * sizeof(uint32_t);
    static constexpr size_t kNodeParamsSize = sizeof(uint32_t) + 2 * sizeof(uint8_t) + 2 * sizeof(int32_t);

    if (!SetNodeBaseParams(Record, Index))
    {
        return false;
    }

    m_GroupType = Record.Read<uint8_t>();
    m_GroupId = Record.Read<uint32_t>();
    m_DefaultId = Record.Read<uint32_t>();
    const bool IsContinuous = Record.Read<uint8_t>() != 0;
    ReadChildren(Record, Index);

    for (uint32_t Left = Record.ReadCount<uint32_t>(kMinCaseSize); Left > 0; --Left)
    {
        std::vector<uint32_t>& Nodes = m_NodesByCase[Record.Read<uint32_t>()];
        Nodes.resize(Record.ReadCount<uint32_t>(sizeof(uint32_t)));

        for (uint32_t& NodeId : Nodes)
        {
            NodeId = Record.Read<uint32_t>();
        }
    }

    // How each child behaves when the switch changes while it plays.
    Record.Skip(uint64_t{ Record.ReadCount<uint32_t>(kNodeParamsSize) } * kNodeParamsSize);

    if (IsContinuous)
    {
        capgras::NotBuilt(0x140A0A510, "switch containers that change what plays when the switch changes");
    }

    return Record.IsAtEnd();
}

bool CAkSwitchCntr::PlayInternal(CAkAudioMgr& Engine, const AkPlayParams& Params)
{
    const uint32_t Case = m_GroupType == kGroupOfStates ? Engine.GetStateMgr().GetState(m_GroupId)
                                                        : Engine.GetSwitchMgr().GetSwitch(m_GroupId, Params.m_Cause.GetObjectId());
    auto Found = m_NodesByCase.find(Case);
    Found = Found != m_NodesByCase.end() ? Found : m_NodesByCase.find(m_DefaultId);
    bool HasStarted = false;

    if (Found != m_NodesByCase.end())
    {
        for (const uint32_t NodeId : Found->second)
        {
            HasStarted |= Engine.PlayNode({ NodeId, false }, Params);
        }
    }

    return HasStarted;
}

bool CAkLayerCntr::SetInitialValues(AkRecordReader& Record, CAkAudioLibIndex& Index)
{
    if (!SetNodeBaseParams(Record, Index))
    {
        return false;
    }

    ReadChildren(Record, Index);

    // None of the game's banks has a layer: curves over the volumes of the children, and cross fades between them.
    if (Record.Read<uint32_t>() != 0)
    {
        capgras::NotBuilt(0x1409DC270, "the layers of a blend container");
        return true;
    }

    Record.Skip(sizeof(uint8_t)); // whether children come and go while it plays

    return Record.IsAtEnd();
}

bool CAkLayerCntr::PlayInternal(CAkAudioMgr& Engine, const AkPlayParams& Params)
{
    bool HasStarted = false;

    for (const uint32_t ChildId : GetChildren())
    {
        HasStarted |= Engine.PlayNode({ ChildId, false }, Params);
    }

    return HasStarted;
}

// ---- What comes later ------------------------------------------------------------------------------------------------------------

std::optional<uint32_t> CAkContinuation::Peek(void)
{
    if (!std::exchange(m_bHasChosen, true))
    {
        m_Chosen = m_Container.ChooseNext(m_Memory, m_RoundsLeft);
    }

    return m_Chosen;
}

AkPlayParams CAkContinuation::MakeParams(void)
{
    AkPlayParams Params;
    Params.m_Cause = m_Outer.m_Cause;
    Params.m_Continuation = shared_from_this();

    // The fade and the place within the step are only for the first.
    if (m_bIsFirst)
    {
        Params.m_FadeTime = m_Outer.m_FadeTime;
        Params.m_FadeCurve = m_Outer.m_FadeCurve;
        Params.m_RunningFade = m_Outer.m_RunningFade;
        Params.m_bStartsModulators = m_Outer.m_bStartsModulators;
    }
    else
    {
        Params.m_Cause.m_LaunchFrame = 0;
        Params.m_bStartsModulators = false; // +0xC5 of the action, 0x1409F2FF0 (read)
    }

    return Params;
}

bool CAkContinuation::PlayNext(CAkAudioMgr& Engine, const CAkTransition* Fade)
{
    static constexpr uint32_t kMaxEmptyChildren = 64; // ours: children without anything to play would be gone round forever

    for (uint32_t Tried = 0; Tried < kMaxEmptyChildren; ++Tried)
    {
        const std::optional<uint32_t> ChildId = Peek();

        if (!ChildId)
        {
            return false;
        }

        m_bHasChosen = false;
        AkPlayParams Params = MakeParams();

        if (Fade != nullptr)
        {
            Params.m_RunningFade = *Fade;
        }

        const bool IsLater = !m_bIsFirst && m_Container.GetTransition() == CAkRanSeqCntr::Transition::Delay;
        const int32_t DelayFrames = IsLater ? AkMillisecondsToFrames(m_Container.GetTransitionTime()) : 0;
        const bool HasStarted = IsLater ? Engine.PlayNodeLater({ *ChildId, false }, Params, DelayFrames, false)
                                        : Engine.PlayNode({ *ChildId, false }, Params);
        m_bIsFirst = m_bIsFirst && !HasStarted;

        if (HasStarted)
        {
            return true;
        }
    }

    return false;
}

void CAkContinuation::Release(CAkAudioMgr& Engine, const CAkTransition* Fade)
{
    const std::shared_ptr<CAkContinuation> KeepAlive = shared_from_this();
    RemoveUser();

    if (m_UserCount == 0 && !PlayNext(Engine, Fade) && m_Outer.m_Continuation)
    {
        m_Outer.m_Continuation->Release(Engine, Fade);
    }
}

std::optional<CAkContinuation::Next> CAkContinuation::TakeCrossFade(std::shared_ptr<CAkContinuation> Run)
{
    // A run inside another one is one of its users, until it is over.
    while (Run && Run->m_UserCount == 1 && !Run->Peek())
    {
        Run = Run->m_Outer.m_Continuation;
    }

    if (!Run || Run->m_UserCount != 1)
    {
        return std::nullopt;
    }

    const CAkRanSeqCntr::Transition Kind = Run->m_Container.GetTransition();

    if (Kind != CAkRanSeqCntr::Transition::CrossFadeAmplitude && Kind != CAkRanSeqCntr::Transition::CrossFadePower)
    {
        return std::nullopt;
    }

    Run->m_bHasChosen = false;

    return Next{ *Run->m_Chosen, Run->MakeParams(), &Run->m_Container };
}

CAkActionPlayAndContinue::CAkActionPlayAndContinue(const AkNodeRef& Target, AkPlayParams Params, bool HasWaited) noexcept
    : CAkAction(0, kType), m_Params(std::move(Params)), m_bHasWaited(HasWaited)
{
    SetTarget(Target);
}

void CAkActionPlayAndContinue::SetCrossFade(uint64_t SoundNumber, uint32_t Milliseconds, AkCurveInterpolation Curve) noexcept
{
    m_FadingSound = SoundNumber;
    m_CrossFadeTime = Milliseconds;
    m_CrossFadeCurve = Curve;
}

void CAkActionPlayAndContinue::Execute(CAkAudioMgr& Engine, const AkPendingAction& Pending)
{
    AkPlayParams Params = m_Params;
    Params.m_Cause.m_LaunchFrame = Pending.m_LaunchFrame;

    if (m_FadingSound != 0 && Engine.StopSound(m_FadingSound, m_CrossFadeTime, m_CrossFadeCurve))
    {
        Params.m_FadeTime = m_CrossFadeTime;
        Params.m_FadeCurve = m_CrossFadeCurve;
    }

    m_bHasWaited ? Engine.StartNode(GetTarget(), Params) : Engine.PlayNode(GetTarget(), Params);

    if (Params.m_Continuation)
    {
        Params.m_Continuation->Release(Engine);
    }
}
