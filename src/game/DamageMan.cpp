#include "game/DamageMan.h"

#include <algorithm>
#include <cmath>

#include "capgras/Log.h"
#include "game/ActorMan.h"
#include "game/CollisionWorld.h"
#include "game/PlayableManager.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr int32_t kNoBall = -1;

DamageMan& DamageMan::GetInstance(void)
{
    static DamageMan s_Instance;

    return s_Instance;
}

DamageMan::DamageMan(void)
{
    m_Hits.reserve(kMaxHits);
}

uint32_t DamageMan::MakeBlow(int32_t Kind) noexcept
{
    static constexpr uint32_t kGreatest = 0xFFFFFFF;

    uint32_t& Next = m_NextBlows[static_cast<size_t>(Kind)];
    const uint32_t Blow = Next;
    Next = Blow >= kGreatest ? 1 : Blow + 1;

    return Blow;
}

bool DamageMan::Add(const DamageInfo& Hit)
{
    static constexpr int32_t kMagic = 3;

    if (m_Hits.size() >= kMaxHits)
    {
        return false;
    }

    DamageInfo& Added = m_Hits.emplace_back(Hit);

    if (Added.m_Kind == kMagic)
    {
        Added.m_Flags |= DamageFlag_Magic_maybe;
    }

    return true;
}

void DamageMan::Execute(void)
{
    std::vector<CActor*> Others;
    bool HasNext = !m_Hits.empty();

    // Whoever is hit may strike back: that hit is for this frame, too, but for one that is made while the last is tried.
    for (size_t Index = 0; HasNext; ++Index)
    {
        HasNext = Index + 1 < m_Hits.size();
        Others.clear();
        Collect(m_Hits[Index], Others);
        ExecuteHit(m_Hits[Index], Others);
    }
}

/**
 * @brief Whom retail tries, as far as it matters. For DamageInfo::Reach::Near it looks only into the cells of the map round the hit
 * (0x14014A330, read); ours tries everybody, and the shape decides: only with a limit of targets could that be somebody else.
 */
void DamageMan::Collect(const DamageInfo& Hit, std::vector<CActor*>& Others)
{
    static constexpr uint32_t kFriends = CActor::Kind_Player | CActor::Kind_Companion;

    CActor* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();
    const bool OnlyFriends = (Hit.m_Teams & ~kFriends) == 0;

    if (!OnlyFriends && Hit.m_Reach == DamageInfo::Reach::Target)
    {
        return;
    }

    // The player is no actor of ActorMan's, and only those are in the list that the other two ways take (0x14014BD90, read).
    if (pPlayer != nullptr && (OnlyFriends ? (Hit.m_Teams & CActor::Kind_Player) != 0 : Hit.m_Reach == DamageInfo::Reach::Near))
    {
        Others.push_back(pPlayer);
    }

    // Not built: with OnlyFriends retail takes the two companions and the book by name.
    for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
    {
        Others.push_back(Actor.get());
    }

    if (Hit.m_MostTargets > 0 && Others.size() > static_cast<size_t>(Hit.m_MostTargets))
    {
        Others.resize(static_cast<size_t>(Hit.m_MostTargets));
    }
}

/** @brief Where the hit is and how it is turned. Without its attacker it is not turned at all. */
static CMatrix GetPlace(const DamageInfo& Hit, const CActor* pAttacker) noexcept
{
    CMatrix Place;

    if (Hit.Has(DamageFlag_InWorld))
    {
        Place = Hit.m_Matrix;
    }
    else if (pAttacker != nullptr)
    {
        Place = pAttacker->GetMatrix() * Hit.m_Matrix;
    }

    Place.SetColumn(tp::K_MATH::kTranslationColumn, Hit.m_Point);

    return Place;
}

/** @brief Whether something of the level stands between the attacker and the ball that was touched. */
static bool IsShielded(const DamageInfo& Hit, const CActor* pAttacker, const CVector& Ball)
{
    static constexpr uint32_t kSolid = ToMask(CollisionGroup::Floor) | ToMask(CollisionGroup::Wall) | ToMask(CollisionGroup::Box); // 0x43
    static constexpr uint32_t kBoxes = ToMask(CollisionGroup::Box);                                                                // 0x40

    const bool OnlyBoxes = Hit.Has(DamageFlag_Unknown800000);

    if (OnlyBoxes && !Hit.Has(DamageFlag_Magic_maybe))
    {
        return false;
    }

    const CVector From = pAttacker != nullptr ? pAttacker->GetWaist() : Hit.m_Point;
    const CollisionHit Between = CollisionWorld::GetInstance().CheckLine(From, Ball, OnlyBoxes ? kBoxes : kSolid);

    if (!Between.m_bHit)
    {
        return false;
    }

    const CActor* const pOwner = CActor::Find({ Between.m_Owner.m_Index, Between.m_Owner.m_Serial });

    return pAttacker == nullptr || pOwner == nullptr || (pOwner != pAttacker && pOwner != pAttacker->GetMaster());
}

int32_t DamageMan::FindTouchedBall(const CActor& Whom, const DamageInfo& Hit, const CMatrix& Place) noexcept
{
    const CVector Axes = Hit.m_Extent * Hit.m_Size;

    for (int32_t Ball = 0; Ball < Whom.GetHitBallCount(); ++Ball)
    {
        const CVector Center = Whom.GetHitBallCenter(Ball);
        const float Radius = Whom.GetHitBallRadius(Ball);
        bool IsTouched = false;

        if (Hit.m_Ring >= 0.0f)
        {
            IsTouched = DamageShape::TouchesRing(Center, Radius, Place, Hit.m_Size, Hit.m_Extent, Hit.m_Ring);
        }
        else if (Hit.IsBall())
        {
            IsTouched = DamageShape::TouchesBall(Center, Radius, Hit.m_Point, Axes.m_X);
        }
        else
        {
            IsTouched = DamageShape::TouchesEllipsoid(Center, Radius, Place, Axes);
        }

        if (IsTouched)
        {
            return Ball;
        }
    }

    return kNoBall;
}

bool DamageMan::TouchesHitBox(const CActor& Whom, const DamageInfo& Hit, const CMatrix& Place) noexcept
{
    const std::optional<CVector> HalfEdges = Whom.GetHitBox();

    if (!HalfEdges)
    {
        return false;
    }

    const CVector Axes = Hit.m_Extent * Hit.m_Size;

    if (Hit.m_Ring >= 0.0f)
    {
        const float Radius = std::min({ HalfEdges->m_X, HalfEdges->m_Y, HalfEdges->m_Z });

        return DamageShape::TouchesRing(Whom.GetWaist(), Radius, Place, Hit.m_Size, Hit.m_Extent, Hit.m_Ring);
    }

    return DamageShape::TouchesBox(Whom.GetWaistMatrix(), *HalfEdges, Place, Hit.IsBall() ? CVector{ Axes.m_X, Axes.m_X, Axes.m_X } : Axes);
}

CollisionHit DamageMan::FindTouchedBody(const CActor& Whom, const DamageInfo& Hit)
{
    if (Whom.GetBodyNumber() == CActor::kNoBody || Hit.m_Ring >= 0.0f || !Hit.IsBall())
    {
        return {};
    }

    const CollisionHit Touch =
        CollisionWorld::GetInstance().CheckSphere(Hit.m_Point, Hit.m_Size * Hit.m_Extent.m_X, ToMask(CollisionGroup::Moving));
    const bool IsItsOwn = Touch.m_bHit && CActor::Find({ Touch.m_Owner.m_Index, Touch.m_Owner.m_Serial }) == &Whom;

    return IsItsOwn ? Touch : CollisionHit{};
}

void DamageMan::ExecuteHit(DamageInfo& Hit, std::span<CActor* const> Others)
{
    CActor* const pTarget = CActor::Find(Hit.m_Target);
    const CActor* const pSpared = CActor::Find(Hit.m_Spared);

    // The target needs to be of no kind. @return whether that was the last one
    const auto Try = [&Hit, pSpared](CActor& Whom, bool IsTarget)
    {
        CActor* const pAttacker = CActor::Find(Hit.m_Attacker);

        if (&Whom == pSpared ||
            (!IsTarget && ((pAttacker != nullptr && &Whom == pAttacker->GetMaster()) || (Whom.GetKind() & Hit.m_Teams) == 0)))
        {
            return false;
        }

        if (!Whom.CanBeHit() || Hit.m_Size <= 0.0f)
        {
            return false;
        }

        const CMatrix Place = GetPlace(Hit, pAttacker);
        int32_t Ball = TouchesHitBox(Whom, Hit, Place) ? 0 : FindTouchedBall(Whom, Hit, Place);
        const CollisionHit Touch = Ball == kNoBall ? FindTouchedBody(Whom, Hit) : CollisionHit{};
        Ball = Touch.m_bHit ? Whom.GetBodyNumber() : Ball;

        if (Ball == kNoBall || (Whom.IsShieldedByWalls() && IsShielded(Hit, pAttacker, Whom.GetHitBallCenter(Ball))))
        {
            return false;
        }

        DamageResult Result;
        Result.m_Ball = Ball;
        Result.m_pHit = &Hit;
        Result.m_Touch = Touch;
        Result.m_Attacker = Hit.m_Attacker;
        Result.m_Target = Whom.GetHandle();

        if (Hit.m_pLeast != nullptr)
        {
            capgras::NotBuilt(0x140538530, "where a blow out of an action pushes");
        }

        const bool HasHit = Whom.AcceptsHit(Hit) && Whom.MeetHit(Hit, Result, Ball);

        if (!HasHit)
        {
            Result.m_Flags |= DamageResult_None;
        }

        if (CActor* const pStill = CActor::Find(Hit.m_Attacker); pStill != nullptr && !pStill->IsDead())
        {
            pStill->OnOwnHit(Whom, Result, Hit);
        }

        return HasHit && Hit.Has(DamageFlag_OnlyOne);
    };

    if (pTarget != nullptr && Try(*pTarget, true))
    {
        return;
    }

    for (CActor* const pOther : Others)
    {
        if (pOther != nullptr && pOther != pTarget && Try(*pOther, false))
        {
            return;
        }
    }

    if (Hit.Has(DamageFlag_HitsBullet | DamageFlag_HitsBullets))
    {
        capgras::NotBuilt(0x14036F9B0, "hits that destroy bullets");
    }
}

bool DamageShape::TouchesBall(const CVector& Center, float Radius, const CVector& Point, float Size) noexcept
{
    const CVector Between = Center - Point;
    const float Reach = Radius + Size;

    return Reach * Reach > tp::K_MATH::DotProduct(Between, Between);
}

bool DamageShape::TouchesEllipsoid(const CVector& Center, float Radius, const CMatrix& Place, const CVector& Axes) noexcept
{
    const CVector Local = tp::K_MATH::Transform(tp::K_MATH::Inverse(Place), Center);
    const CVector Part = { Local.m_X / (Axes.m_X + Radius), Local.m_Y / (Axes.m_Y + Radius), Local.m_Z / (Axes.m_Z + Radius) };

    return tp::K_MATH::GetLength(Part) <= 1.0f;
}

bool DamageShape::TouchesBox(const CMatrix& Box, const CVector& HalfEdges, const CMatrix& Place, const CVector& Axes) noexcept
{
    static constexpr float kThinnest = 0.0001f;
    static constexpr int32_t kRounds = 32;
    static constexpr int32_t kEdges = 3;

    // Where the hit is a ball of one metre, the box is a slanted one. The point of it that is nearest to the middle of the ball is found
    // edge by edge; there is only one lowest point, so that it cannot go wrong.
    const CMatrix ToHit = tp::K_MATH::Inverse(Place);
    const CVector Middle = tp::K_MATH::Transform(ToHit, Box.GetColumn(tp::K_MATH::kTranslationColumn));
    const auto Squeeze = [&Axes](const CVector& Way)
    {
        return CVector{ Way.m_X / std::max(Axes.m_X, kThinnest), Way.m_Y / std::max(Axes.m_Y, kThinnest),
                        Way.m_Z / std::max(Axes.m_Z, kThinnest) };
    };
    const float Halves[kEdges] = { HalfEdges.m_X, HalfEdges.m_Y, HalfEdges.m_Z };
    const int32_t Columns[kEdges] = { tp::K_MATH::kLeftColumn, tp::K_MATH::kUpColumn, tp::K_MATH::kForwardColumn };
    CVector Edges[kEdges];
    float Shares[kEdges] = {};
    CVector Nearest = Squeeze(Middle);

    for (int32_t Edge = 0; Edge < kEdges; ++Edge)
    {
        const CVector End = Box.GetColumn(tp::K_MATH::kTranslationColumn) + Box.GetColumn(Columns[Edge]) * Halves[Edge];
        Edges[Edge] = Squeeze(tp::K_MATH::Transform(ToHit, End) - Middle);
    }

    for (int32_t Round = 0; Round < kRounds; ++Round)
    {
        for (int32_t Edge = 0; Edge < kEdges; ++Edge)
        {
            const float Squared = tp::K_MATH::DotProduct(Edges[Edge], Edges[Edge]);

            if (Squared > 0.0f)
            {
                const float Next = std::clamp(Shares[Edge] - tp::K_MATH::DotProduct(Nearest, Edges[Edge]) / Squared, -1.0f, 1.0f);
                Nearest = Nearest + Edges[Edge] * (Next - Shares[Edge]);
                Shares[Edge] = Next;
            }
        }
    }

    return tp::K_MATH::DotProduct(Nearest, Nearest) <= 1.0f;
}

bool DamageShape::TouchesRing(const CVector& Center, float Radius, const CMatrix& Place, float Size, const CVector& Extent,
                              float Thickness) noexcept
{
    const CVector Between = Center - Place.GetColumn(tp::K_MATH::kTranslationColumn);
    const float Outer = Radius + Size;
    const float Inner = std::max(Outer - Thickness, 0.0f);

    const CVector Local = { tp::K_MATH::DotProduct(Between, Place.GetColumn(tp::K_MATH::kLeftColumn)),
                            tp::K_MATH::DotProduct(Between, Place.GetColumn(tp::K_MATH::kUpColumn)),
                            tp::K_MATH::DotProduct(Between, Place.GetColumn(tp::K_MATH::kForwardColumn)) };
    const float Squared = tp::K_MATH::DotProduct(Local, Local);

    if (Outer * Outer < Squared || Squared < Inner * Inner)
    {
        return false;
    }

    const auto IsInside = [Radius, Size](float Way, float Part)
    { return std::fabs(Way) <= (Part >= 0.0f ? Part * Size + Radius : Radius - Part); };

    return IsInside(Local.m_X, Extent.m_X) && IsInside(Local.m_Y, Extent.m_Y) && IsInside(Local.m_Z, Extent.m_Z);
}
