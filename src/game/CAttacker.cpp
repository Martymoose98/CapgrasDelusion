#include "game/CAttacker.h"

#include <utility>

#include "capgras/Log.h"
#include "game/CActorVehicle.h"
#include "game/DamageInfo.h"
#include "game/DamageMan.h"

using tp::K_MATH::CVector;

/** @brief Where a numbered place of the model is, or the middle of the body. */
static CVector FindPlace(const CActorVehicle& Who, int32_t Part) noexcept
{
    if (Part == EnemyHit::kNoPart)
    {
        return Who.GetWaist();
    }

    if (!Who.HasPart(Part))
    {
        capgras::Log("an enemy strikes with place %d, which its model does not have", Part);
    }

    return Who.GetPartPlace(Part).GetColumn(tp::K_MATH::kTranslationColumn);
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
    Info.m_Direction = Who.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
    Info.m_Flags = Hit.m_Flags | DamageFlag_InWorld;
    Info.m_Teams = Who.GetTargets();
    Info.m_Extent = { 1.0f, 1.0f, 1.0f };
    Info.m_Ring = -1.0f;

    const CVector First = FindPlace(Who, Hit.m_FirstPart);

    if (Hit.m_LastPart == EnemyHit::kNoPart)
    {
        Info.m_Point = First;
        Info.m_Size = Hit.m_Radius;

        if (Info.m_Size > 0.0f)
        {
            DamageMan::GetInstance().Add(Info);
        }

        return;
    }

    const CVector Way = FindPlace(Who, Hit.m_LastPart) - First;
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

void CAttacker::Update(CActorVehicle& Who)
{
    if (!m_bIsOn)
    {
        return;
    }

    if (!Who.GetPlayingNumber().has_value() || Who.HasMotionEnded())
    {
        m_bIsOn = false;

        return;
    }

    Hits Asked;
    const float Frame = Who.GetMotionFrame();
    const float Before = std::exchange(m_FrameBefore, Frame);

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

        if (m_Blows[Index] == 0 || (Before < Hit.m_NewBlowAt && Hit.m_NewBlowAt <= Frame))
        {
            m_Blows[Index] = DamageMan::GetInstance().MakeBlow(Hit.m_Kind);
        }

        Add(Who, Hit, m_Blows[Index]);
    }
}
