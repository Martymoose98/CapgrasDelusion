#include "game/BulletAims.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

#include "game/ActorMan.h"
#include "game/GameRandom.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr float kDegreesPerRadian = 180.0f / std::numbers::pi_v<float>;

void BulletAims::Add(const CActor& Actor, int32_t Point) noexcept
{
    if (m_Count < kMost)
    {
        m_Aims[static_cast<size_t>(m_Count++)] = { Actor.GetHandle(), Point };
    }
}

void BulletAims::AddPlace(const CVector& Place) noexcept
{
    if (m_Count < kMost)
    {
        m_Aims[static_cast<size_t>(m_Count++)] = { .m_bIsPlace = true, .m_Place = Place };
    }
}

const BulletAims::Aim* BulletAims::GetFor(int32_t Bullet) const noexcept
{
    return m_Count > 0 && Bullet >= 0 ? &m_Aims[static_cast<size_t>(Bullet % m_Count)] : nullptr;
}

bool BulletAims::IsInCone(const CVector& Axis, const CVector& Direction, float Cone) noexcept
{
    const float Cosine = std::clamp(tp::K_MATH::DotProduct(Axis, Direction), -1.0f, 1.0f);
    const float Angle = std::fabs(std::acos(Cosine) * kDegreesPerRadian);

    return Angle + Angle <= Cone;
}

BulletAims BulletAims::Find(const ShootAbility& Shot, uint32_t Kinds, const CMatrix& Place, const CActor* pShooter)
{
    static constexpr float kFar = 10000.0f; // metres, as good as no limit

    const float Distance = Shot.m_AimDistance > 0.0f ? Shot.m_AimDistance : kFar;
    const CVector From = Place.GetColumn(tp::K_MATH::kTranslationColumn);
    const CVector Axis = Place.GetColumn(tp::K_MATH::kForwardColumn);
    const auto GetDistance = [&From](const CVector& To) { return tp::K_MATH::GetLength(To - From); };

    // Not built: the player among them, for those that enemies shoot (0x14014A580 finds whoever is in the cells of the map).
    std::vector<const CActor*> Near;

    for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
    {
        if ((Actor->GetKind() & Kinds) == 0 || Actor.get() == pShooter || Actor->GetHitBallCount() <= 0 || !Actor->IsAlive() ||
            !Actor->IsShown() || Actor->IsDead() || Actor->IsNeverHomedAt())
        {
            continue;
        }

        const CVector Way = Actor->GetWaist() - From;

        if (Shot.m_AimCone > 0.0f && tp::K_MATH::HasLength(Way) && !IsInCone(Axis, tp::K_MATH::Normalize(Way), Shot.m_AimCone))
        {
            continue;
        }

        Near.push_back(Actor.get());
    }

    BulletAims Aims;

    if (Shot.m_Choice == ShootAbility::AimChoice::Nearest)
    {
        // 0x14014D6A0 (read at its caller), by the actor's own place.
        std::stable_sort(Near.begin(), Near.end(), [&GetDistance](const CActor* pLeft, const CActor* pRight)
                         { return GetDistance(pLeft->GetPosition()) < GetDistance(pRight->GetPosition()); });

        for (const CActor* const pActor : Near)
        {
            for (int32_t Ball = 0; Ball < pActor->GetHitBallCount() && Aims.m_Count < Shot.m_AimCount; ++Ball)
            {
                if (GetDistance(pActor->GetHitBallCenter(Ball)) <= Distance)
                {
                    Aims.Add(*pActor, Ball);
                }
            }
        }

        return Aims;
    }

    std::erase_if(Near, [&](const CActor* pActor) { return GetDistance(pActor->GetWaist()) > Distance; });

    for (int32_t Index = 0; Index < Shot.m_AimCount && !Near.empty(); ++Index)
    {
        const CActor& Chosen = *Near[static_cast<size_t>(GameRandom::Get()) % Near.size()];
        Aims.Add(Chosen, GameRandom::Get() % Chosen.GetHitBallCount());
    }

    return Aims;
}
