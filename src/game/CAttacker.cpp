#include "game/CAttacker.h"

#include <utility>

#include "capgras/Log.h"
#include "game/BattleSense.h"
#include "game/CActorVehicle.h"
#include "game/DamageInfo.h"
#include "game/DamageMan.h"
#include "game/SnowEffectMan.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

/** @brief Where a numbered place of the model is, or the middle of the body. */
static CMatrix FindPlace(const CActorVehicle& Who, int32_t Part) noexcept
{
    if (Part == EnemyHit::kNoPart)
    {
        return Who.GetWaistMatrix();
    }

    if (!Who.HasPart(Part))
    {
        capgras::Log("an enemy strikes with place %d, which its model does not have", Part);
    }

    return Who.GetPartPlace(Part);
}

void CAttacker::Add(CActorVehicle& Who, const EnemyHit& Hit, uint32_t Blow)
{
    DamageInfo Info;
    Info.m_Attacker = Who.GetHandle();
    Info.m_Kind = Hit.m_Kind;
    Info.m_Reach = DamageInfo::Reach::Near;
    Info.m_Blow = Blow;
    Info.m_Life = Hit.m_Life;
    Info.m_Endurance = Hit.m_Endurance;
    Info.m_Guard = Hit.m_Guard;
    Info.m_ThrowForce = Hit.m_ThrowForce;
    Info.m_Bonus = Hit.m_Bonus;
    Info.m_Direction =
        tp::K_MATH::HasLength(Hit.m_Direction) ? Hit.m_Direction : Who.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
    Info.m_Flags = Hit.m_Flags | DamageFlag_InWorld;
    Info.m_Teams = Who.GetTargets();
    Info.m_Extent = { 1.0f, 1.0f, 1.0f };
    Info.m_Ring = -1.0f;

    const CMatrix FirstPlace = FindPlace(Who, Hit.m_FirstPart);
    const CVector First = FirstPlace.GetColumn(tp::K_MATH::kTranslationColumn);

    // One ball for one place: 0x1402A81C1 (read).
    if (Hit.m_LastPart == EnemyHit::kNoPart || Hit.m_LastPart == Hit.m_FirstPart)
    {
        Info.m_Point = tp::K_MATH::Transform(FirstPlace, Hit.m_Offset);
        Info.m_Size = Hit.m_Radius;

        if (Info.m_Size > 0.0f)
        {
            DamageMan::GetInstance().Add(Info);
        }

        return;
    }

    const CVector Way = FindPlace(Who, Hit.m_LastPart).GetColumn(tp::K_MATH::kTranslationColumn) - First;
    const float Length = tp::K_MATH::GetLength(Way);

    if (Length <= 0.0f || Hit.m_BallCount < 2)
    {
        return;
    }

    const float Steps = static_cast<float>(Hit.m_BallCount - 1);
    Info.m_Size = Length / Steps / 2.0f;

    for (int32_t Ball = 0; Ball < Hit.m_BallCount; ++Ball)
    {
        Info.m_Point = First + Way * (static_cast<float>(Ball) / Steps);
        DamageMan::GetInstance().Add(Info);
    }
}

bool CAttacker::FindTrails(std::span<const TrailOfMotion> Rows, int32_t Motion, Trails& Found) noexcept
{
    size_t Count = 0;
    Found = {};

    for (const TrailOfMotion& Next : Rows)
    {
        if (Next.m_Motion == Motion && Count < Found.size())
        {
            Found[Count++] = Next.m_Trail;
        }
    }

    return Count > 0;
}

void CAttacker::StopTrail(OwnTrail& Which) noexcept
{
    if (std::exchange(Which.m_bIsThere, false))
    {
        SnowEffectMan::GetInstance().Stop(Which.m_Effect, false);
    }
}

void CAttacker::StopTrails(void) noexcept
{
    for (OwnTrail& Next : m_Trails)
    {
        StopTrail(Next);
    }

    m_TrailMotion = -1;
}

void CAttacker::UpdateTrails(const CActorVehicle& Who, int32_t Motion, float Before, float Frame, float Seconds)
{
    if (Motion != m_TrailMotion)
    {
        StopTrails();
        m_TrailMotion = Motion;

        Trails Rows;
        const bool HasSome = Who.GetAttackTrails(Rows, static_cast<CActorVehicle::MotionNumber>(Motion));

        for (size_t Index = 0; Index < kHits; ++Index)
        {
            m_Trails[Index].m_Row = HasSome ? Rows[Index] : EnemyTrail{};
        }
    }

    const auto GetPlace = [&Who](int32_t Part) { return Part == EnemyHit::kNoPart ? Who.GetMatrix() : Who.GetPartPlace(Part); };
    const auto HasPassed = [Before, Frame](float Which) { return Before < Which && Frame >= Which; };
    SnowEffectMan& Effects = SnowEffectMan::GetInstance();

    for (OwnTrail& Next : m_Trails)
    {
        const EnemyTrail& Row = Next.m_Row;

        if (Row.m_Effect == 0)
        {
            continue;
        }

        const CMatrix Place = GetPlace(Row.m_FirstPart);

        if (Row.m_From < 0.0f ? !Next.m_bIsThere : HasPassed(Row.m_From))
        {
            StopTrail(Next);
            Next.m_Effect = Effects.CreateByNumber(Row.m_Effect, Place);
            Next.m_Blade.Begin(Next.m_Effect);
            Next.m_bIsThere = true;

            if (tp::effect_lib::CEffect* const pEffect = Effects.Find(Next.m_Effect))
            {
                pEffect->SetScale({ Row.m_Size, Row.m_Size, Row.m_Size, Row.m_Size });
            }
        }

        if (!Next.m_bIsThere)
        {
            continue;
        }

        if (Row.m_LastPart != EnemyHit::kNoPart && Row.m_LastPart != Row.m_FirstPart)
        {
            Next.m_Blade.Add({ Place.GetColumn(tp::K_MATH::kTranslationColumn),
                               GetPlace(Row.m_LastPart).GetColumn(tp::K_MATH::kTranslationColumn) },
                             Seconds);
        }
        else if (tp::effect_lib::CEffect* const pEffect = Effects.Find(Next.m_Effect))
        {
            pEffect->SetTransform(Place);
        }

        if (HasPassed(Row.m_To))
        {
            StopTrail(Next);
        }
    }
}

void CAttacker::Update(CActorVehicle& Who, float Seconds)
{
    if (!m_bIsOn)
    {
        return;
    }

    // Some blows go round and round.
    if (!Who.GetPlayingNumber().has_value() || (Who.HasMotionEnded() && !Who.IsStriking()))
    {
        Stop();

        return;
    }

    Hits Asked;
    const float Frame = Who.GetMotionFrame();
    const float Before = std::exchange(m_FrameBefore, Frame);
    UpdateTrails(Who, static_cast<int32_t>(*Who.GetPlayingNumber()), Before, Frame, Seconds);

    if (!Who.GetAttackHits(Asked, *Who.GetPlayingNumber(), Frame))
    {
        // The next hit belongs to another blow.
        m_Blows = {};

        return;
    }

    for (size_t Index = 0; Index < kHits; ++Index)
    {
        const EnemyHit& Hit = Asked[Index];

        if (Hit.m_Flags == 0)
        {
            continue;
        }

        if (Hit.m_SameBlowAs != EnemyHit::kNoHit)
        {
            m_Blows[Index] = m_Blows[static_cast<size_t>(Hit.m_SameBlowAs)];
        }
        else if (m_Blows[Index] == 0 || (Before < Hit.m_NewBlowAt && Hit.m_NewBlowAt <= Frame) ||
                 (Hit.m_NewBlowEvery > 0.0f && BattleSense::HappensWithin(Hit.m_NewBlowEvery, Seconds)))
        {
            m_Blows[Index] = DamageMan::GetInstance().MakeBlow(Hit.m_Kind);
        }

        Add(Who, Hit, m_Blows[Index]);
    }
}
