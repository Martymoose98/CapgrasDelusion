#include "game/ActorCrowd.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <memory>
#include <utility>

#include "game/ActorMan.h"
#include "game/CActor.h"

using tp::K_MATH::CVector;

static constexpr float kGap = 0.01f; // 0x140D4F030, metres that are left between two

ActorCrowd ActorCrowd::Find(const CVector& Place, const CActor& Except)
{
    std::vector<std::pair<float, CActor*>> Found;

    for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
    {
        if (Actor.get() != &Except && !Actor->IsDead() && Actor->IsActive() && Actor->IsSolid())
        {
            Found.emplace_back(tp::K_MATH::GetLength(Actor->GetPosition() - Place) - Actor->GetRadius(), Actor.get());
        }
    }

    std::stable_sort(Found.begin(), Found.end(), [](const auto& Left, const auto& Right) { return Left.first < Right.first; });
    Found.resize(std::min(Found.size(), kMost));

    ActorCrowd Crowd;
    std::transform(Found.begin(), Found.end(), std::back_inserter(Crowd.m_Near), [](const auto& Entry) { return Entry.second; });

    return Crowd;
}

/** @brief The end of 0x140148EF0: over the ground for those who stand, and any way for those who fly. */
static CVector GetPlaceOutside(const CActor& Pushed, const CVector& Center, float Distance) noexcept
{
    const CVector Waist = Pushed.GetWaist();
    CVector Away = Waist - Center;

    if (Pushed.IsFlying_maybe())
    {
        return Center + tp::K_MATH::GetDirection(Away) * (Distance + kGap);
    }

    const float Height = Away.m_Y;
    Away.m_Y = 0.0f;
    const float Length = tp::K_MATH::GetLength(Away);

    return Waist + tp::K_MATH::GetDirection(Away) * (std::sqrt(Distance * Distance - Height * Height) - Length + kGap);
}

bool ActorCrowd::PushAside(const Sphere& Pusher, float Weight, size_t Index)
{
    static constexpr int32_t kMostSteps = 1024; // +0x67BD4 of retail's manager
    static constexpr size_t kMostAtOnce = 12;   // +0x67BD0

    if (++m_Steps > kMostSteps || Index >= m_Near.size())
    {
        return false;
    }

    CActor& Pushed = *m_Near[Index];
    const float Radius = Pushed.GetRadius();
    const float Distance = Radius + Pusher.m_Radius;

    if (!Pushed.IsSolid() || tp::K_MATH::GetLength(Pushed.GetWaist() - Pusher.m_Center) >= Distance)
    {
        return true;
    }

    if (Pushed.GetWeight() > Weight)
    {
        return false;
    }

    const Sphere Next = { GetPlaceOutside(Pushed, Pusher.m_Center, Distance), Radius };
    const size_t End = std::min(Index + 1 + kMostAtOnce, m_Near.size());

    // First whom the pushed one runs into there, then whom the one that pushes it does.
    for (const Sphere& Which : { Next, Pusher })
    {
        for (size_t Other = Index + 1; Other < End; ++Other)
        {
            if (!PushAside(Which, Weight, Other))
            {
                return false;
            }
        }
    }

    Pushed.SetWay(Next.m_Center - Pushed.GetWaist());

    return true;
}

bool ActorCrowd::MakeRoom(CActor& Mover)
{
    const CVector Waist = Mover.GetWaist();
    const CVector Wanted = Mover.GetWay();
    const bool IsInAir = Mover.IsInAir();
    const size_t Heavier = std::min(m_Near.size(), kMostHeavier);

    Sphere Next = { Waist + CVector{ Wanted.m_X, IsInAir ? Wanted.m_Y : 0.0f, Wanted.m_Z }, Mover.GetRadius() };
    Mover.DropWay();

    for (size_t Index = 0; Index < Heavier; ++Index)
    {
        const CActor& Other = *m_Near[Index];

        if (Other.GetWeight() > Mover.GetWeight() && Other.IsSolid())
        {
            Other.PushOut(Next.m_Center, Next.m_Radius, !IsInAir);
        }
    }

    m_Steps = 0;

    if (m_Near.empty() || PushAside(Next, Mover.GetWeight(), 0))
    {
        Mover.SetWay(Next.m_Center - Waist);
        return true;
    }

    // Somebody cannot give way: it stops at the first one ahead that it is in.
    for (size_t Index = 0; Index < Heavier; ++Index)
    {
        const CActor& Other = *m_Near[Index];

        if (!Other.IsSolid() || tp::K_MATH::DotProduct(Other.GetPosition() - Mover.GetPosition(), Wanted) < 0.0f)
        {
            continue;
        }

        const CVector OtherWaist = Other.GetWaist();
        const CVector Away = Next.m_Center - OtherWaist;
        const float Distance = Other.GetRadius() + Next.m_Radius;

        if (Distance > tp::K_MATH::GetLength(Away))
        {
            Mover.SetWay(OtherWaist + tp::K_MATH::GetDirection(Away) * (Distance + kGap) - Waist);

            return false;
        }
    }

    Mover.SetWay(Next.m_Center - Waist);

    return true;
}

/** @brief Not built: slot 21, which holds some classes back. */
void ActorCrowd::MovePushed(float Seconds, uint32_t Frame)
{
    for (CActor* const pActor : m_Near)
    {
        if (pActor->HasWay())
        {
            pActor->CollideWithLevel(Seconds, Frame);
            pActor->ApplyWay();
        }
    }
}
