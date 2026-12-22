#include "game/GuardWalk.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>
#include <string>

#include "game/ActionCommands.h"
#include "game/ActorActionBody.h"
#include "game/CCamera.h"

namespace snow
{

using command::GuardWalkBlends;
using command::GuardWalkFeet;
using command::GuardWalkMotions;
using command::GuardWalkPhase;
using tp::fwk::ActionCommand;
using tp::fwk::ActionCommandExecutorBase;

static constexpr float kSecondsPerFrame = 0.016666668f;
static constexpr float kPi = std::numbers::pi_v<float>;

/** @brief Whether a way lies on the lower one of the two tracks. In 0x1405936C0 (read). */
static int32_t GetTrack(WalkWay Which, bool HasDiagonals) noexcept
{
    static constexpr int32_t kTracks[] = { 0, 1, 1, 0, 0, 0, 1, 1 };
    static constexpr int32_t kTracksOfFour[] = { 0, 1, 0, 1 };

    const auto Index = static_cast<size_t>(Which);

    return HasDiagonals || Index >= std::size(kTracksOfFour) ? kTracks[Index] : kTracksOfFour[Index];
}

/** @brief One way at the beginning, the other at the end, evenly in between; at either end a little counts as if it were there. */
static WalkMix Mix(WalkWay From, WalkWay To, float Angle, float Length, float NearFrom, float NearTo) noexcept
{
    const float Part = std::clamp((Angle - NearFrom) / (Length - NearFrom - NearTo), 0.0f, 1.0f);

    return { From, To, 1.0f - Part, Part };
}

WalkMix GuardWalk::Choose(float Angle, bool HasDiagonals) noexcept
{
    static constexpr float kDegree = kPi / 180.0f;
    static constexpr float kQuarter = kPi / 2.0f;
    static constexpr float kNear = 1.0f * kDegree;         // half of 0x1412FC908 and of 0x1412FC90C
    static constexpr float kNearDiagonal = 5.0f * kDegree; // half of 0x1412FC910
    static constexpr float kFrontLeft = 50.0f * kDegree;   // 0x1412FC914, from ahead
    static constexpr float kRightBack = 45.0f * kDegree;   // 0x1412FC918, from the right

    using enum WalkWay;

    const bool IsLeft = Angle > 0.0f;
    const float Away = std::fabs(Angle);
    const bool IsAhead = Away <= kQuarter;
    const float Past = IsAhead ? Away : Away - kQuarter; // from ahead, or from the side

    if (!HasDiagonals || (IsAhead && !IsLeft) || (!IsAhead && IsLeft))
    {
        const WalkWay Side = IsLeft ? Left : Right;

        return IsAhead ? Mix(Front, Side, Past, kQuarter, kNear, kNear) : Mix(Side, Back, Past, kQuarter, kNear, kNear);
    }

    const float Diagonal = IsAhead ? kFrontLeft : kRightBack;
    const WalkWay First = IsAhead ? Front : Right;
    const WalkWay Last = IsAhead ? Left : Back;
    const WalkWay AsFirst = IsAhead ? FrontLeft : RightBack;
    const WalkWay AsLast = IsAhead ? LeftFront : BackRight;

    return Past <= Diagonal ? Mix(First, AsFirst, Past, Diagonal, kNear, kNearDiagonal)
                            : Mix(AsLast, Last, Past - Diagonal, kQuarter - Diagonal, kNearDiagonal, kNear);
}

void GuardWalk::SetPhase(GuardWalkPhase::Phase Phase) noexcept
{
    if (Phase == GuardWalkPhase::Phase::FromStart)
    {
        m_bFromStart = true;

        return;
    }

    m_bHasNewPhase = Phase != GuardWalkPhase::Phase::Begin && m_Phase != Phase;
    m_Phase = Phase;

    for (auto& Row : m_Blends)
    {
        Row.fill(kBlendFrames);
    }
}

void GuardWalk::SetFeet(const GuardWalkFeet& Feet) noexcept
{
    const auto Take = [this](WalkWay Which, const GuardWalkFeet::Feet& Source)
    {
        Way& Target = m_Ways[static_cast<size_t>(Which)];
        Target.m_FeetCount = static_cast<size_t>(std::clamp(Source.m_Count, 0, static_cast<int32_t>(kMostFeet)));
        std::copy_n(Source.m_Feet.Get(), Target.m_FeetCount, Target.m_Feet.begin());
    };

    Take(WalkWay::Front, Feet.m_OfFront);
    Take(WalkWay::Back, Feet.m_OfBack);
    Take(WalkWay::Left, Feet.m_OfLeft);
    Take(WalkWay::Right, Feet.m_OfRight);
    Take(WalkWay::RightBack, Feet.m_OfRightBack);
    Take(WalkWay::BackRight, Feet.m_OfBackRight);
    Take(WalkWay::LeftFront, Feet.m_OfLeftFront);
    Take(WalkWay::FrontLeft, Feet.m_OfFrontLeft);
}

void GuardWalk::SetBlends(const GuardWalkBlends& Blends) noexcept
{
    // From which way to which, in the order of the command.
    static constexpr uint8_t kPairs[GuardWalkBlends::kPairs][2] = {
        { 0, 3 }, { 0, 4 }, { 0, 5 }, { 2, 6 }, { 2, 7 }, { 2, 1 }, { 3, 0 }, { 3, 4 }, { 3, 5 }, { 1, 6 }, { 1, 7 }, { 1, 2 },
        { 6, 7 }, { 6, 1 }, { 6, 2 }, { 7, 6 }, { 7, 1 }, { 7, 2 }, { 4, 5 }, { 4, 3 }, { 4, 0 }, { 5, 4 }, { 5, 3 }, { 5, 0 },
    };

    for (size_t Index = 0; Index < GuardWalkBlends::kPairs; ++Index)
    {
        m_Blends[kPairs[Index][0]][kPairs[Index][1]] = Blends.m_Blends[Index].m_Frames;
    }
}

bool GuardWalk::HasDiagonals(void) const noexcept
{
    return std::all_of(m_Ways.begin() + static_cast<size_t>(WalkWay::RightBack), m_Ways.end(),
                       [](const Way& Each) { return Each.m_Motion >= 0; });
}

/** @brief 0x140591AD0 (read). */
void GuardWalk::FindMotion(ActorActionBody& Actor, WalkWay Which, const char* Name)
{
    static constexpr const char* kEnds[] = { "_f", "_r", "_b", "_l", "_rb", "_br", "_lf", "_fl" };

    MotionWork& Motions = Actor.GetMotionWork();
    Way& Target = m_Ways[static_cast<size_t>(Which)];
    const std::string Full = std::string(Name) + kEnds[static_cast<size_t>(Which)];

    // By the foot that is ahead now, as the phase before has it.
    bool IsOther = false;
    Target.m_FootFrame = 0.0f;

    if (m_Phase == GuardWalkPhase::Phase::Begin)
    {
        Target.m_FeetCount = 0;
        Target.m_FootBlend = 0.0f;
    }

    const float Now = Motions.GetFrameOf(GetTrack(Which, HasDiagonals()));

    for (size_t Index = 0; Index < Target.m_FeetCount; ++Index)
    {
        if (const GuardWalkFeet::Foot& Foot = Target.m_Feet[Index]; Foot.m_Frame >= 0.0f && Now >= Foot.m_Frame)
        {
            IsOther = Foot.m_bOther != 0;
            Target.m_FootFrame = Foot.m_Frame;
            Target.m_FootBlend = Foot.m_BlendFrames;
        }
    }

    Target.m_Motion = IsOther ? Motions.Find((Full + "2").c_str()) : -1;
    Target.m_Motion = Target.m_Motion >= 0 ? Target.m_Motion : Motions.Find(Full.c_str());
}

void GuardWalk::SetMotions(ActorActionBody& Actor, const GuardWalkMotions& Motions)
{
    const uint8_t Kind = Actor.GetWeaponKind();
    const char* const pName = Motions.m_Motions[Kind < GuardWalkMotions::kWeapons ? Kind : 0].Get();

    if (pName == nullptr)
    {
        return;
    }

    // The four between the others first: which track the others are on hangs on whether they are there.
    for (const WalkWay Which : { WalkWay::RightBack, WalkWay::BackRight, WalkWay::LeftFront, WalkWay::FrontLeft, WalkWay::Front,
                                 WalkWay::Back, WalkWay::Left, WalkWay::Right })
    {
        FindMotion(Actor, Which, pName);
    }

    m_bIsActive = true;
    m_BlendFrames = Motions.m_BlendFrames;
    m_ShareFrames = Motions.m_ShareFrames;
    Update(Actor, 0.0f, true, Motions.m_bGoesOn != 0);
}

/** @brief 0x140591860 (read). */
void GuardWalk::Play(ActorActionBody& Actor, WalkWay Which, float Share, bool IsFirst, bool GoesOn, bool Moves, float Frame)
{
    static constexpr float kLeastBlend = 10.0f;      // 0x140AC06B0
    static constexpr float kLeastShareFrames = 10.0f;

    if (Which == WalkWay::None)
    {
        return;
    }

    MotionWork& Motions = Actor.GetMotionWork();
    const Way& Wanted = m_Ways[static_cast<size_t>(Which)];
    const int32_t Track = GetTrack(Which, HasDiagonals());
    const int32_t Before = Motions.GetMotionOf(Track);
    const bool IsLoop = m_Phase == GuardWalkPhase::Phase::Loop;

    if (IsFirst || Before != Wanted.m_Motion)
    {
        if (!IsLoop || Before != Wanted.m_Motion)
        {
            float Blend = m_bHasNewPhase ? Wanted.m_FootBlend : m_BlendFrames;

            if (IsLoop && !m_bHasNewPhase)
            {
                const auto Other = std::ranges::find(m_Ways, Before, &Way::m_Motion);
                Blend = Other != m_Ways.end() ? m_Blends[static_cast<size_t>(Other - m_Ways.begin())][static_cast<size_t>(Which)] : Blend;
            }

            Motions.PlayOn(Track, Wanted.m_Motion, std::max(Blend, kLeastBlend));
        }

        // Also of a loop that goes on: with that it is not at its end any more, for which the action waits.
        if (m_bHasNewPhase && m_Phase == GuardWalkPhase::Phase::End)
        {
            Motions.SetFrameOf(Track, std::max(Frame - Wanted.m_FootFrame, 0.0f));
        }
        else if (!m_bFromStart && (GoesOn || Before != Wanted.m_Motion))
        {
            Motions.SetFrameOf(Track, Frame);
        }
    }

    if (Moves)
    {
        Motions.SetShareOf(Track, Track != 0 ? Share : 1.0f, std::max(m_ShareFrames, kLeastShareFrames) * kSecondsPerFrame);
    }
}

/** @brief Not built: that a turn while the walk begins ends the beginning (+0x3BF of the controller; who reads it is not known). */
void GuardWalk::Update(ActorActionBody& Actor, float Seconds, bool IsFirst, bool GoesOn)
{
    static constexpr float kHoldFrames = 3.0f; // 0x1412FC91C: another pair has to be asked for so long

    MotionWork& Motions = Actor.GetMotionWork();

    // Another motion of the whole body has taken its place: 0x1405935D0 (read), but who asks for it was not found.
    m_bIsActive = m_bIsActive && (IsFirst || Motions.HasSecondTrack());

    if (!m_bIsActive)
    {
        return;
    }

    const tp::K_MATH::CVector& Stick = Actor.GetStick();
    const bool Moves = tp::K_MATH::GetLength(Stick) > 0.0f && m_Phase != GuardWalkPhase::Phase::End;
    const float Angle = Moves ? std::remainder(CCamera::GetYawOf(Stick) - Actor.GetYaw(), 2.0f * kPi) : 0.0f;
    WalkMix New = Moves ? Choose(Angle, HasDiagonals()) : WalkMix{ m_First, m_Second };
    const bool IsOther = New.m_First != m_First || New.m_Second != m_Second;

    m_OtherSeconds += IsOther ? Seconds : 0.0f;
    const bool IsHeld = !IsFirst && IsOther && m_OtherSeconds < kHoldFrames * kSecondsPerFrame;

    if (IsHeld)
    {
        New.m_First = m_First;
        New.m_Second = m_Second;
    }
    else
    {
        m_OtherSeconds = 0.0f;
    }

    if (New.m_First == WalkWay::None || New.m_Second == WalkWay::None)
    {
        if (!IsFirst)
        {
            return;
        }

        New = { WalkWay::Front, WalkWay::Right };
    }

    const float Frame = Motions.GetFrameOf(0);
    const bool SharesChange = Moves && !IsHeld;
    Motions.BeginSecondTrack();
    Play(Actor, New.m_First, New.m_FirstShare, IsFirst, GoesOn, SharesChange, Frame);
    Play(Actor, New.m_Second, New.m_SecondShare, IsFirst, GoesOn, SharesChange, Frame);

    m_First = New.m_First;
    m_Second = New.m_Second;
    m_bFromStart = false;
    m_bHasNewPhase = m_bHasNewPhase && m_Phase != GuardWalkPhase::Phase::End;
}

static GuardWalk* FindWalk(ActionCommandExecutorBase& Executor)
{
    return static_cast<ActionCommandExecutor&>(Executor).GetActor().GetGuardWalk();
}

static void SetWalkMotions(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    if (GuardWalk* const pWalk = FindWalk(Executor))
    {
        pWalk->SetMotions(static_cast<ActionCommandExecutor&>(Executor).GetActor(), Command.As<GuardWalkMotions>());
    }
}

static void SetWalkPhase(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    if (GuardWalk* const pWalk = FindWalk(Executor))
    {
        pWalk->SetPhase(Command.As<GuardWalkPhase>().m_Phase);
    }
}

static void SetWalkFeet(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    if (GuardWalk* const pWalk = FindWalk(Executor))
    {
        pWalk->SetFeet(Command.As<GuardWalkFeet>());
    }
}

static void SetWalkBlends(ActionCommandExecutorBase& Executor, const ActionCommand& Command)
{
    if (GuardWalk* const pWalk = FindWalk(Executor))
    {
        pWalk->SetBlends(Command.As<GuardWalkBlends>());
    }
}

void AddGuardWalkCommands(std::span<ActionCommandExecutorBase::Handler> Handlers) noexcept
{
    Handlers[GuardWalkMotions::kType] = &SetWalkMotions;
    Handlers[GuardWalkPhase::kType] = &SetWalkPhase;
    Handlers[GuardWalkFeet::kType] = &SetWalkFeet;
    Handlers[GuardWalkBlends::kType] = &SetWalkBlends;
}

} // namespace snow
