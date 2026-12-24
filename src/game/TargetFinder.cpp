#include "game/TargetFinder.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>

#include "game/ActionMarkers.h"
#include "game/ActorMan.h"
#include "game/CCamera.h"
#include "game/CollisionWorld.h"
#include "libtp/math/Frustum.h"

namespace snow
{

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

/** @brief What all candidates of one frame are measured by. */
struct TargetFinder::Frames
{
    const CActor* m_pPlayer;
    CVector m_Waist;
    CMatrix m_Camera;
    CMatrix m_Body;
    CVector m_ReachCenter; // before the camera, or before the body
    CVector m_OtherReachCenter;
    CVector m_Stick; // of length 1, or nothing
    tp::K_MATH::Frustum m_Seen;
    const TargetSpec::Reach* m_pReach;
    const TargetSpec::ByAngle* m_pByAngle;
    const TargetSpec::ByDistance* m_pByDistance;
    float m_OffsetLength;
    bool m_bIsOwnCamera;
};

static CVector Normalize(const CVector& Way) noexcept
{
    const float Length = tp::K_MATH::GetLength(Way);

    return Length > 0.0f ? Way * (1.0f / Length) : CVector{ 0.0f, 0.0f, 1.0f };
}

static float Wrap(float Angle) noexcept
{
    return std::remainder(Angle, 2.0f * std::numbers::pi_v<float>);
}

static float GetDistance(const CVector& From, const CVector& To) noexcept
{
    return tp::K_MATH::GetLength(To - From);
}

/** @brief The best value within the first bound, the worst beyond the second, and evenly between them. */
static float Rate(float Value, const float (&Bounds)[2], float Worst, float Best) noexcept
{
    const float Passed = Value <= Bounds[0] ? 0.0f : Value >= Bounds[1] ? 1.0f : (Value - Bounds[0]) / (Bounds[1] - Bounds[0]);

    return (Best - Worst) * (1.0f - Passed) + Worst;
}

/** @brief Whoever has a reason comes first. 0x140C1C5C8. */
static float GetReasonScore(TargetFinder::Reason Why) noexcept
{
    static constexpr float kScores[] = { 200.0f, 100.0f, 90.0f, 80.0f, 70.0f, 60.0f, 50.0f, 40.0f, 0.0f };

    return kScores[static_cast<size_t>(Why)];
}

/** @brief How straight ahead it is. 0x140545190 (read). */
static float RateAngles(const TargetSpec::ByAngle& Spec, const CMatrix& Frame, const CVector& Direction) noexcept
{
    const CVector Ahead = Frame.GetColumn(tp::K_MATH::kForwardColumn);
    const float Pitch = Wrap(CCamera::GetPitchOf(Direction) - CCamera::GetPitchOf(Ahead));
    const float Yaw = Wrap(CCamera::GetYawOf(Direction) - CCamera::GetYawOf(Ahead));

    // Looking down is positive.
    const float ByPitch = Rate(std::fabs(Pitch), Pitch >= 0.0f ? Spec.m_Down : Spec.m_Up, Spec.m_WorstPitch, Spec.m_BestPitch);
    const float BySide = Rate(std::fabs(Yaw), Spec.m_Side, Spec.m_WorstYaw, Spec.m_BestYaw);

    return (ByPitch + BySide) / 2.0f;
}

bool TargetFinder::IsAmong(Free Whom, const CActor& Actor) noexcept
{
    switch (Whom)
    {
    case Free::AllButBosses:
        return !Actor.IsBoss();
    case Free::Bosses:
        return Actor.IsBoss();
    case Free::Everybody:
        return true;
    default:
        return false;
    }
}

void TargetFinder::JudgeBall(const Frames& From, const CActor& Actor, float Radius, Reason Why, int32_t Ball)
{
    Target New;
    New.m_Actor = Actor.GetHandle();
    New.m_Ball = Ball;
    New.m_Place = Actor.GetAimPoint(Ball);
    New.m_Reason = Why;

    if (Radius >= 0.0f)
    {
        const bool HasNoRange = IsAmong(m_FreeOfRange, Actor);
        New.m_bIsFar = !HasNoRange && GetDistance(From.m_ReachCenter, New.m_Place) > Radius;
        New.m_bIsOffScreen = !IsAmong(m_FreeOfPicture, Actor) && !From.m_Seen.HasSphere(New.m_Place, 0.0f);

        if ((!HasNoRange && GetDistance(From.m_Waist, New.m_Place) > From.m_OffsetLength + From.m_pReach->m_Radius) ||
            (!From.m_bIsOwnCamera && (New.m_bIsFar || New.m_bIsOffScreen)))
        {
            return;
        }

        static constexpr uint32_t kBetween = ToMask(CollisionGroup::Floor) | ToMask(CollisionGroup::Wall);
        const CollisionHit Hit = CollisionWorld::GetInstance().CheckLine(From.m_Waist, New.m_Place, kBetween);

        // Whoever bears a mark does not hide it (inferred: retail lets two owners be there, and the first is the actor).
        const CActor* const pOwner = Hit.m_bHit ? CActor::Find({ Hit.m_Owner.m_Index, Hit.m_Owner.m_Serial }) : nullptr;

        if (Hit.m_bHit && (pOwner == nullptr || (pOwner != &Actor && pOwner != Actor.GetMaster())))
        {
            return;
        }
    }

    const CVector Way = New.m_Place - From.m_Waist;
    const CVector Flat = { Way.m_X, 0.0f, Way.m_Z };

    if (tp::K_MATH::GetLength(From.m_Stick) > 0.0f)
    {
        const float Angle = Wrap(CCamera::GetYawOf(Normalize(Flat)) - CCamera::GetYawOf(From.m_Stick));
        New.m_StickDistance = std::fabs(Angle) <= m_pSpec->m_StickAngle ? tp::K_MATH::GetLength(Way) : -1.0f;
    }

    if (Why == Reason::None)
    {
        const auto IsIt = [&New](const Memory& Known)
        { return Known.m_Actor == New.m_Actor && (Known.m_Ball < 0 || Known.m_Ball == New.m_Ball); };
        const auto Found = std::find_if(m_Memories.begin(), m_Memories.end(), IsIt);
        New.m_Reason = Found != m_Memories.end() ? static_cast<Reason>(Found - m_Memories.begin()) : Reason::None;
    }

    const auto& [Metres, Worst, Best] = *From.m_pByDistance;
    const bool IsSameHeight = Actor.IsInAir() == From.m_pPlayer->IsInAir();
    const float Factor = IsSameHeight ? m_pSpec->m_SameHeightFactor : m_pSpec->m_OtherHeightFactor;
    const float ByDistance = Rate(tp::K_MATH::GetLength(Flat), Metres, Worst, Best);
    New.m_Score = (RateAngles(*From.m_pByAngle, From.m_Camera, Normalize(Way)) + ByDistance) * Factor;
    New.m_ScoreOfBody = (RateAngles(*From.m_pByAngle, From.m_Body, Normalize(Way)) + ByDistance) * Factor;
    m_Targets.push_back(New);
}

void TargetFinder::Judge(const Frames& From, const CActor& Actor, float Radius, Reason Why, int32_t OnlyBall)
{
    if (!Actor.IsAlive() || Actor.IsNeverLocked())
    {
        return;
    }

    for (int32_t Ball = 0; Ball < Actor.GetAimPointCount(); ++Ball)
    {
        if (OnlyBall >= 0 && Ball != OnlyBall)
        {
            continue;
        }

        const bool WasTarget = Radius >= 0.0f && m_Before == Actor.GetHandle() && m_BallBefore == Ball;
        JudgeBall(From, Actor, WasTarget ? From.m_pReach->m_KeepRadius : Radius, Why, Ball);
    }
}

void TargetFinder::KeepLocked(const Frames& From)
{
    const Memory& Locked = Get(Reason::Locked);
    const CActor* const pActor = CActor::Find(Locked.m_Actor);

    if (pActor == nullptr)
    {
        // The marks are gone, and their bearer is still there.
        m_bLocksAgain = m_bLocksAgain || CActor::Find(m_MarkOf) != nullptr;

        return;
    }

    const ActionMarkers& Marks = ActionMarkers::GetInstance();

    if (Locked.m_Actor == Marks.GetDummy() && Marks.FindWhose() != nullptr)
    {
        m_MarkOf = Marks.FindWhose()->GetHandle();
        m_MarkPlace = pActor->GetAimPoint(std::max(Locked.m_Ball, 0));
    }

    const bool IsGone = !pActor->IsAlive() || Locked.m_Ball >= pActor->GetAimPointCount() || Marks.IsOn(*pActor);

    const float Reach = From.m_OffsetLength + From.m_pReach->m_KeepRadius;

    const bool IsAway = !IsAmong(m_FreeOfRange, *pActor) &&
                        GetDistance(From.m_Waist, pActor->GetAimPoint(std::max(Locked.m_Ball, 0))) > Reach;

    if (IsGone || IsAway)
    {
        m_LetGo = Locked.m_Actor;
        Forget(Reason::Locked);
        m_bLocksAgain = true;
    }
}

const TargetFinder::Target* TargetFinder::FindInPlace(void) const noexcept
{
    const ActionMarkers& Marks = ActionMarkers::GetInstance();
    const CActor* const pBefore = CActor::Find(m_LetGo);
    const bool IsForMarks = pBefore != nullptr && Marks.IsOn(*pBefore);
    const CActor::Handle Wanted = IsForMarks ? Marks.GetDummy() : m_MarkOf;
    const Target* pFound = nullptr;

    if (CActor::Find(Wanted) == nullptr)
    {
        return nullptr;
    }

    // Of the bearer it is the point that is nearest to where the mark was.
    for (const Target& Other : m_Targets)
    {
        const bool IsNearer = pFound == nullptr || GetDistance(Other.m_Place, m_MarkPlace) < GetDistance(pFound->m_Place, m_MarkPlace);

        if (Other.m_Actor == Wanted && (IsForMarks || IsNearer))
        {
            pFound = &Other;
        }
    }

    return pFound;
}

void TargetFinder::LockAgain(void) noexcept
{
    const Target* const pInPlace = FindInPlace();
    const Target* pNext = pInPlace;

    for (const Target& Other : m_Targets)
    {
        if (pInPlace != nullptr)
        {
            break;
        }

        const auto GetScore = [](const Target& One) { return One.m_ScoreOfBody + GetReasonScore(One.m_Reason); };

        if (!Other.m_bIsFar && !Other.m_bIsOffScreen && (pNext == nullptr || GetScore(Other) > GetScore(*pNext)))
        {
            pNext = &Other;
        }
    }

    if (pNext != nullptr && !IsLocked())
    {
        Get(Reason::Locked) = { pNext->m_Actor, pNext->m_Ball, 0.0f };
    }

    m_bLocksAgain = false;
    m_LetGo = {};
    m_MarkOf = {};
}

void TargetFinder::LockNext(const Frames& From)
{
    Memory& Locked = Get(Reason::Locked);
    const CActor* const pActor = CActor::Find(Locked.m_Actor);

    if (pActor == nullptr)
    {
        return;
    }

    const float Ahead = CCamera::GetYawOf(From.m_Camera.GetColumn(tp::K_MATH::kForwardColumn));
    const CVector Origin = From.m_bIsOwnCamera ? From.m_Waist : From.m_Camera.GetColumn(tp::K_MATH::kTranslationColumn);

    // A greater angle is further to the left.
    const auto GetSide = [&](const CVector& Place)
    { return Wrap(CCamera::GetYawOf({ Place.m_X - Origin.m_X, 0.0f, Place.m_Z - Origin.m_Z }) - Ahead); };
    const float Now = GetSide(pActor->GetAimPoint(std::max(Locked.m_Ball, 0)));
    const bool IsToLeft = m_NextSide < 0.0f;
    const Target* pNext = nullptr;
    float Nearest = 0.0f;

    for (const Target& Other : m_Targets)
    {
        const float Side = IsToLeft ? GetSide(Other.m_Place) - Now : Now - GetSide(Other.m_Place);
        const bool IsItself = Other.m_Actor == Locked.m_Actor && Other.m_Ball == Locked.m_Ball;

        if (!IsItself && Side >= 0.0f && (pNext == nullptr || Side < Nearest))
        {
            pNext = &Other;
            Nearest = Side;
        }
    }

    if (pNext != nullptr)
    {
        Locked = { pNext->m_Actor, pNext->m_Ball, 0.0f };
    }

    if (const CActor* const pLocked = CActor::Find(Locked.m_Actor))
    {
        Judge(From, *pLocked, -1.0f, Reason::Locked, Locked.m_Ball);
    }
}

void TargetFinder::Update(const View& From, float Seconds)
{
    static constexpr float kStickSeconds = 1.5f;
    static constexpr float kAspect = 16.0f / 9.0f; // the picture's, whatever the window's
    static constexpr Reason kFading[] = { Reason::Attacker, Reason::LastHit, Reason::Stick, Reason::LastTarget };

    m_Targets.clear();

    if (m_pSpec == nullptr || From.m_pPlayer == nullptr)
    {
        Clear();

        return;
    }

    const size_t Which = From.m_bIsOwnCamera ? 0 : 1;
    const TargetSpec::Reach& Reach = m_pSpec->m_Reaches[Which];
    const CVector Offset = { Reach.m_Offset[0], Reach.m_Offset[1], Reach.m_Offset[2] };
    const CameraState& Picture = CameraManager::GetInstance().GetState();

    Frames Now = {};
    Now.m_pPlayer = From.m_pPlayer;
    Now.m_Body = From.m_pPlayer->GetWaistMatrix();
    Now.m_Waist = Now.m_Body.GetColumn(tp::K_MATH::kTranslationColumn);
    Now.m_Camera = From.m_bIsOwnCamera ? From.m_Camera : Now.m_Body;
    Now.m_Seen = tp::K_MATH::ToView(tp::K_MATH::Inverse(Picture.m_View), tp::K_MATH::MakeFrustum(Picture.GetProjection(kAspect)));
    Now.m_pReach = &Reach;
    Now.m_pByAngle = &m_pSpec->m_ByAngle[Which];
    Now.m_pByDistance = &m_pSpec->m_ByDistance[Which];
    Now.m_OffsetLength = tp::K_MATH::GetLength(Offset);
    Now.m_bIsOwnCamera = From.m_bIsOwnCamera;
    Now.m_Stick = tp::K_MATH::GetLength(From.m_Stick) > 0.0f ? Normalize(From.m_Stick) : CVector();

    // Before the camera, but over the ground: however steeply it looks down.
    CMatrix ReachFrame = Now.m_Body;

    if (From.m_bIsOwnCamera)
    {
        ReachFrame = tp::K_MATH::MakeRotationY(CCamera::GetYawOf(From.m_Camera.GetColumn(tp::K_MATH::kForwardColumn)));
        ReachFrame.SetColumn(tp::K_MATH::kTranslationColumn, From.m_Camera.GetColumn(tp::K_MATH::kTranslationColumn));
    }

    Now.m_ReachCenter = tp::K_MATH::Transform(ReachFrame, Offset);
    KeepLocked(Now);

    const CActor* const pLocked = CActor::Find(Get(Reason::Locked).m_Actor);
    const CActor* const pAttacker = CActor::Find(Get(Reason::Attacker).m_Actor);

    if (pLocked != nullptr && m_NextSide == 0.0f)
    {
        Judge(Now, *pLocked, -1.0f, Reason::Locked, Get(Reason::Locked).m_Ball);
    }

    if (pAttacker != nullptr)
    {
        Judge(Now, *pAttacker, -1.0f, Reason::Attacker, kAnyBall);
    }

    for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
    {
        // Who bears marks is no target: the marks are, as an actor of their own.
        const bool Counts = (Actor->GetKind() & From.m_pPlayer->GetTargets()) != 0 && !ActionMarkers::GetInstance().IsOn(*Actor);

        if (Counts && Actor.get() != pLocked && Actor.get() != pAttacker)
        {
            Judge(Now, *Actor, Reach.m_Radius, Reason::None, kAnyBall);
        }
    }

    // The nearest one to which the stick points comes before all but what is more urgent.
    Target* pByStick = nullptr;

    for (Target& Next : m_Targets)
    {
        const bool Counts = Next.m_StickDistance >= 0.0f && !Next.m_bIsFar && !Next.m_bIsOffScreen;

        if (Counts && (pByStick == nullptr || Next.m_StickDistance < pByStick->m_StickDistance))
        {
            pByStick = &Next;
        }
    }

    if (pByStick != nullptr)
    {
        pByStick->m_Reason = std::min(pByStick->m_Reason, Reason::Mark);
        Get(Reason::Stick) = { pByStick->m_Actor, pByStick->m_Ball, kStickSeconds };
    }

    if (m_NextSide != 0.0f)
    {
        LockNext(Now);
        m_NextSide = 0.0f;
    }

    for (Memory& Known : m_Memories)
    {
        const CActor* const pActor = CActor::Find(Known.m_Actor);

        if (pActor != nullptr && !pActor->IsAlive())
        {
            Known = {};
        }

        Known.m_Seconds -= Known.m_Seconds > 0.0f ? Seconds : 0.0f;
    }

    const auto IsBetter = [](const Target& One, const Target& Other)
    {
        const bool IsOneHidden = One.m_bIsFar || One.m_bIsOffScreen;
        const bool IsOtherHidden = Other.m_bIsFar || Other.m_bIsOffScreen;

        return IsOneHidden != IsOtherHidden ? IsOtherHidden
                                            : One.m_Score + GetReasonScore(One.m_Reason) > Other.m_Score + GetReasonScore(Other.m_Reason);
    };

    std::stable_sort(m_Targets.begin(), m_Targets.end(), IsBetter);

    if (m_bLocksAgain)
    {
        LockAgain();
    }

    const Target* const pBest = GetBest();
    m_Before = pBest != nullptr ? pBest->m_Actor : CActor::Handle();
    m_BallBefore = pBest != nullptr ? pBest->m_Ball : kAnyBall;

    if (pBest == nullptr)
    {
        Forget(Reason::LastTarget);
    }
    else
    {
        Memory& Reminder = Get(pBest->m_Reason);
        Reminder.m_Ball = Reminder.m_Ball < 0 ? pBest->m_Ball : Reminder.m_Ball;

        if (CActor::Find(Get(Reason::LastTarget).m_Actor) == nullptr)
        {
            Get(Reason::LastTarget) = { pBest->m_Actor, pBest->m_Ball, m_pSpec->m_LastTargetSeconds };
        }
    }

    for (const Reason Why : kFading)
    {
        if (Get(Why).m_Seconds <= 0.0f)
        {
            Forget(Why);
        }
    }
}

const TargetFinder::Target* TargetFinder::GetBest(void) const noexcept
{
    const bool HasOne = !m_Targets.empty() && !m_Targets.front().m_bIsFar && !m_Targets.front().m_bIsOffScreen;

    return HasOne ? &m_Targets.front() : nullptr;
}

bool TargetFinder::Lock(void) noexcept
{
    if (m_Targets.empty())
    {
        return false;
    }

    Get(Reason::Locked) = { m_Targets.front().m_Actor, m_Targets.front().m_Ball, 0.0f };

    return true;
}

void TargetFinder::Lock(const CActor& Actor) noexcept
{
    Get(Reason::Locked) = { Actor.GetHandle(), 0, 0.0f };
}

void TargetFinder::Remember(const CActor& Actor, Reason Why, int32_t Ball) noexcept
{
    const float Seconds = m_pSpec == nullptr        ? 0.0f
                          : Why == Reason::Attacker ? m_pSpec->m_AttackerSeconds
                          : Why == Reason::LastHit  ? m_pSpec->m_LastHitSeconds
                                                    : 0.0f;
    Get(Why) = { Actor.GetHandle(), Ball, Seconds };

    // Whoever is hit lets go of what it had locked.
    if (Why == Reason::Attacker)
    {
        Unlock();
    }
}

void TargetFinder::Clear(void) noexcept
{
    m_Targets.clear();
    m_Memories = {};
    m_Before = {};
    m_BallBefore = kAnyBall;
    m_NextSide = 0.0f;
    m_bLocksAgain = false;
    m_FreeOfRange = Free::Nobody;
    m_FreeOfPicture = Free::Nobody;
    m_LetGo = {};
    m_MarkOf = {};
}

} // namespace snow
