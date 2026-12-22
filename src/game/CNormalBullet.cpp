#include "game/CNormalBullet.h"

#include <algorithm>
#include <cmath>

#include "capgras/Log.h"
#include "game/CollisionWorld.h"
#include "game/DamageMan.h"
#include "game/SnowEffectMan.h"
#include "libtp/effect_lib/EffectMath.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr CVector kUp = { 0.0f, 1.0f, 0.0f };

/** @brief Looks along a direction from a place. 0x1400DFFC0 (read). */
static CMatrix LookAlong(const CVector& Direction, const CVector& Up, const CVector& Place) noexcept
{
    using tp::effect_lib::Vector4;

    CMatrix Matrix = tp::effect_lib::LookAlong(Vector4{ Direction.m_X, Direction.m_Y, Direction.m_Z }, Vector4{ Up.m_X, Up.m_Y, Up.m_Z });
    Matrix.SetColumn(tp::K_MATH::kTranslationColumn, Place);

    return Matrix;
}

/** @brief Stands on a wall or a floor, y along its normal. 0x140127000 (read). */
static CMatrix StandOn(const CVector& Normal, const CVector& Place) noexcept
{
    static constexpr CVector kHint = { 0.0f, 0.0f, 1.0f }; // 0x140D4F0F0

    const CVector Side = tp::K_MATH::Cross(tp::K_MATH::Normalize(Normal), kHint);

    return LookAlong(tp::K_MATH::Cross(tp::K_MATH::HasLength(Side) ? tp::K_MATH::Normalize(Side) : kUp, Normal), Normal, Place);
}

CNormalBullet::CNormalBullet(const BulletAbility& Row, const BulletLook& Look, float Strength, bool HitsBullets) noexcept
    : m_Row(Row), m_Look(Look), m_Strength(Strength), m_Flags(DamageFlag_Magic_maybe), m_MoreTargets(Row.m_MoreTargets),
      m_AimDelay(Row.m_AimDelay), m_Extent{ Row.m_Extent[0], Row.m_Extent[1], Row.m_Extent[2] }, m_Ring(Row.m_Ring)
{
    static constexpr int32_t kFlightOfBeams = 19;

    m_Seconds = Row.m_Seconds;
    m_Speed = GetWayPerFrame(Row.m_Speed);
    m_Size = Row.m_Size;

    m_Flags |= Row.m_Throw == BulletAbility::Throw::Near ? DamageFlag_Throws : 0;
    m_Flags |= Row.m_Throw == BulletAbility::Throw::Far ? DamageFlag_ThrowsFar : 0;
    m_Flags |= static_cast<int32_t>(Row.m_Flight) == kFlightOfBeams ? DamageFlag_Unknown800000 : DamageFlag_HasDirection;
    m_Flags |= Row.m_Guard < 0 ? DamageFlag_SparesGuard : 0;
    m_Flags |= Row.m_Gift == 1 ? DamageFlag_Unknown1000000 : 0;
    m_Flags |= HitsBullets ? DamageFlag_HitsBullet : 0;

    if (Row.m_LastSize >= 0.0f)
    {
        m_Growth = (Row.m_LastSize - Row.m_Size) / Row.m_Seconds;
    }

    m_ExtentGrowth = (CVector{ Row.m_LastExtent[0], Row.m_LastExtent[1], Row.m_LastExtent[2] } - m_Extent) * (1.0f / Row.m_Seconds);

    if (Row.m_Ring < 0.0f || Row.m_LastRing < 0.0f)
    {
        m_Ring = -1.0f;
    }
    else
    {
        m_RingGrowth = (Row.m_LastRing - Row.m_Ring) / Row.m_Seconds;
    }
}

void CNormalBullet::SetOrder(const BulletOrder& Order) noexcept
{
    static constexpr int32_t kNumbersOfElectric[] = { 0, 257, 258 };

    CBulletCtrl::SetOrder(Order);

    if (m_Row.m_Electric == 1 || m_Row.m_Electric == 2)
    {
        m_Order.m_Number = kNumbersOfElectric[m_Row.m_Electric];
    }
}

void CNormalBullet::ShowEffect(int32_t Number, float Scale, const float (&Color)[3], const CMatrix& Place)
{
    static constexpr float kGamma = 2.2f;

    if (Number <= 0)
    {
        return;
    }

    SnowEffectMan& Effects = SnowEffectMan::GetInstance();

    if (tp::effect_lib::CEffect* const pEffect = Effects.Find(Effects.CreateByNumber(static_cast<uint32_t>(Number), Place)))
    {
        const auto ToLight = [](float Value) { return std::pow(std::clamp(Value, 0.0f, 1.0f), kGamma); };

        pEffect->SetColor({ ToLight(Color[0]), ToLight(Color[1]), ToLight(Color[2]), 1.0f });
        pEffect->SetScale({ Scale, Scale, Scale, Scale });
    }
}

void CNormalBullet::PlaySound(const BulletSound& Sound, const CVector& Place)
{
    if (Sound.m_Number > 0)
    {
        CAudioMan::GetInstance().PlaySe(static_cast<uint32_t>(Sound.m_Number), &Place, Sound.m_Volume);
    }
}

bool CNormalBullet::Begin(void)
{
    static constexpr float kGamma = 2.2f;

    const CMatrix Place = GetWaistMatrix();
    const CVector Middle = Place.GetColumn(tp::K_MATH::kTranslationColumn);
    SnowEffectMan& Effects = SnowEffectMan::GetInstance();

    PlaySound(m_Row.m_Begins, Middle);

    if (m_Row.m_Flies.m_Number > 0)
    {
        m_FlyingSound = CAudioMan::GetInstance().PlaySe(static_cast<uint32_t>(m_Row.m_Flies.m_Number), &Middle, m_Row.m_Flies.m_Volume);
    }

    for (size_t Index = 0; Index < m_Effects.size(); ++Index)
    {
        if (m_Look.m_FlyingNumbers[Index] <= 0)
        {
            continue;
        }

        m_Effects[Index] = Effects.CreateByNumber(static_cast<uint32_t>(m_Look.m_FlyingNumbers[Index]), Place);

        if (tp::effect_lib::CEffect* const pEffect = Effects.Find(m_Effects[Index]))
        {
            const auto ToLight = [this, Index](size_t Part)
            { return std::pow(std::clamp(m_Look.m_FlyingColors[Part][Index], 0.0f, 1.0f), kGamma); };
            const float Scale = m_Look.m_FlyingScales[Index];

            pEffect->SetColor({ ToLight(0), ToLight(1), ToLight(2), 1.0f });
            pEffect->SetScale({ Scale, Scale, Scale, Scale });

            if (m_Row.m_EffectSize > 0.0f)
            {
                pEffect->SetSpeed(1.0f / m_Row.m_Seconds);
            }
        }
    }

    CMatrix Muzzle = Place;
    Muzzle.SetColumn(tp::K_MATH::kTranslationColumn, Middle + Place.GetColumn(tp::K_MATH::kForwardColumn) * m_Look.m_BeginAhead);
    ShowEffect(m_Look.m_BeginNumber, m_Look.m_BeginScale, m_Look.m_BeginColor, Muzzle);

    return CBulletCtrl::Begin();
}

bool CNormalBullet::FindAim(float Seconds, CVector& Place) noexcept
{
    const CActor* const pAim = Find(m_Aim.m_Actor);

    if (pAim == nullptr)
    {
        return false;
    }

    if (m_AimDelay > 0.0f)
    {
        m_AimDelay -= Seconds;

        return false;
    }

    if (m_AimSeconds > m_Row.m_AimSeconds)
    {
        return false;
    }

    m_AimSeconds += m_Row.m_AimSeconds > 0.0f ? Seconds : 0.0f;

    // Points for aiming are the same as the balls for hits, as far as the actors here go.
    const int32_t Point = m_Aim.m_Point < BulletAims::kFirstTargetPoint ? m_Aim.m_Point : m_Aim.m_Point - BulletAims::kFirstTargetPoint;
    Place = Point < pAim->GetHitBallCount() ? pAim->GetHitBallCenter(Point) : pAim->GetWaist();

    return true;
}

CVector CNormalBullet::TurnTo(const CVector& Forward, const CVector& ToAim, float Turn) noexcept
{
    static constexpr float kLeast = 0.3f;

    const CVector Way = (tp::K_MATH::Normalize(ToAim) - Forward) * Turn + Forward;
    const float Length = tp::K_MATH::GetLength(Way);

    return tp::K_MATH::Normalize(Way) * std::clamp(Length, kLeast, 1.0f);
}

void CNormalBullet::MoveToAim(float Seconds) noexcept
{
    CVector Aim;

    if (!FindAim(Seconds, Aim))
    {
        MoveStraight(Seconds);

        return;
    }

    if (m_Row.m_Gift != 0)
    {
        capgras::NotBuilt(0x140320DA0, "bullets that give something and turn the quicker the nearer they are");
    }

    const float Frames = Seconds * kFramesPerSecond;
    const CVector Way = TurnTo(m_Matrix.GetColumn(tp::K_MATH::kForwardColumn), Aim - GetWaist(), m_Row.m_TurnRate * Frames);

    m_Matrix = LookAlong(Way, kUp, GetPosition());
    SetWay(Way * (m_Speed * Frames));
}

void CNormalBullet::Move(float Seconds)
{
    using Flight = BulletAbility::Flight;

    switch (m_Row.m_Flight)
    {
    case Flight::Straight:
    case Flight::StraightToo:
    case Flight::StraightAlso:
        m_bMeetsWalls = m_Row.m_AimSeconds == 0.0f; // 0x140321730 (read)
        m_bMeetsFloors = m_bMeetsWalls;
        MoveStraight(Seconds);
        break;

    case Flight::Homing:
        MoveToAim(Seconds);
        break;

    default:
        capgras::NotBuilt(0x1400127A0, "the other ways to fly: such a bullet goes straight on");
        MoveStraight(Seconds);
        break;
    }

    if (m_Row.m_RepeatSeconds >= 0.0f)
    {
        m_BlowSeconds += Seconds;

        if (m_BlowSeconds > m_Row.m_RepeatSeconds)
        {
            RenewBlow();
            m_BlowSeconds = 0.0f;
        }
    }

    if (m_Row.m_MarkWhen != 0 || m_Row.m_MarkInterval > 0.0f || m_Row.m_ShakeWhen != 0)
    {
        capgras::NotBuilt(0x14031D520, "bullets that shoot themselves, or shake the camera");
    }

    if (m_Row.m_GroundEffect > 0)
    {
        capgras::NotBuilt(0x14031E730, "the effect on the ground below a bullet");
    }

    m_Size += m_Growth * Seconds;
    m_Extent = m_Extent + m_ExtentGrowth * Seconds;
    m_Ring += m_RingGrowth * Seconds;

    if (m_Row.m_EffectSize <= 0.0f)
    {
        return;
    }

    const auto ToScale = [this](float Part) { return (Part < 0.0f ? -Part : Part * m_Size) / m_Row.m_EffectSize; };

    for (const tp::effect_lib::CEffectHandle Effect : m_Effects)
    {
        if (tp::effect_lib::CEffect* const pEffect = SnowEffectMan::GetInstance().Find(Effect))
        {
            pEffect->SetScale({ ToScale(m_Extent.m_X), ToScale(m_Extent.m_Y), ToScale(m_Extent.m_Z), 0.0f });
        }
    }
}

void CNormalBullet::AddHit(float Size)
{
    const auto Scale = [this](int32_t Value) { return static_cast<int32_t>(static_cast<float>(Value) * m_Strength); };
    const auto Choose = [](int32_t Ordered, int32_t Own) { return Ordered >= 0 ? Ordered : Own; };
    const CVector Forward = m_Matrix.GetColumn(tp::K_MATH::kForwardColumn);

    DamageInfo Hit;
    Hit.m_Attacker = GetHandle();
    Hit.m_Kind = m_Order.m_Kind;
    Hit.m_Reach = DamageInfo::Reach::Near;
    Hit.m_Blow = m_Blow;
    Hit.m_ThrowForce = m_Row.m_ThrowForce;
    Hit.m_Bonus = m_Row.m_Bonus;
    Hit.m_Flags = m_Flags | m_Order.m_Flags;
    Hit.m_Teams = m_Teams;
    Hit.m_Point = GetWaist() + Forward * m_Row.m_Ahead;
    Hit.m_Direction = Forward;
    Hit.m_Size = Size;
    Hit.m_Extent = m_Extent;
    Hit.m_Ring = m_Ring;
    Hit.m_Number = m_Order.m_Number;

    if (m_Order.m_Kind != BulletOrder().m_Kind)
    {
        Hit.m_Flags &= ~static_cast<uint32_t>(DamageFlag_Magic_maybe);
    }

    // Below 0 they are metres, but only a ring takes them like that.
    if (m_Ring < 0.0f && Size > 0.0f)
    {
        Hit.m_Extent.m_X = m_Extent.m_X < 0.0f ? -m_Extent.m_X / Size : m_Extent.m_X;
        Hit.m_Extent.m_Y = m_Extent.m_Y < 0.0f ? -m_Extent.m_Y / Size : m_Extent.m_Y;
        Hit.m_Extent.m_Z = m_Extent.m_Z < 0.0f ? -m_Extent.m_Z / Size : m_Extent.m_Z;
    }

    if (m_Row.m_Gift == 0)
    {
        // However weak the shot is, it hurts a little.
        const int32_t Life = m_Strength > 0.0f ? std::max(Scale(m_Row.m_Life), 1) : Scale(m_Row.m_Life);
        Hit.m_Life = Choose(m_Order.m_Life, Life);
        Hit.m_Endurance = Choose(m_Order.m_Endurance, Scale(m_Row.m_Endurance));
        Hit.m_Guard = Choose(m_Order.m_Guard, Scale(m_Row.m_Guard));
    }

    DamageMan::GetInstance().Add(Hit);
}

void CNormalBullet::OnMeetLevel(const CollisionHit& Hit)
{
    static constexpr float kOffWall = 0.1f; // metres, 0x140AF8360

    // Those flights jump off, unless +0x08 of the row says 2.
    static constexpr int32_t kFlightsThatJumpOff[] = { 9, 13 };

    if (m_Row.m_Gift != 0)
    {
        return;
    }

    const CActor* const pOwner = Find({ Hit.m_Owner.m_Index, Hit.m_Owner.m_Serial });

    if (pOwner != nullptr && pOwner == GetMaster())
    {
        return;
    }

    if (std::ranges::find(kFlightsThatJumpOff, static_cast<int32_t>(m_Row.m_Flight)) != std::end(kFlightsThatJumpOff))
    {
        capgras::NotBuilt(0x14031CC20, "bullets that jump off the level");
    }

    const CVector Place = Hit.m_Point + Hit.m_Normal * kOffWall;
    const CMatrix Shown = m_Look.m_LevelByNormal != 0 ? StandOn(Hit.m_Normal, Place)
                                                      : LookAlong(m_Matrix.GetColumn(tp::K_MATH::kForwardColumn), kUp, Place);

    ShowEffect(m_Look.m_LevelNumber, m_Look.m_LevelScale, m_Look.m_LevelColor, Shown);
    PlaySound(m_Row.m_MeetsLevel, Place);
    End();
}

/** @brief On the ball that was touched, on the side from which the bullet came. A part of 0x14031EFC0 (read). */
static CMatrix GetTouchedPlace(const CActor& Target, int32_t Ball, const CVector& From) noexcept
{
    const bool IsThere = Ball >= 0 && Ball < Target.GetHitBallCount();
    const CVector Center = IsThere ? Target.GetHitBallCenter(Ball) : Target.GetWaist();
    const CVector Way = tp::K_MATH::Normalize(From - Center);

    return LookAlong(Way, kUp, Center + Way * (IsThere ? Target.GetHitBallRadius(Ball) : 0.0f));
}

void CNormalBullet::OnOwnHit(CActor& Target, const DamageResult& Result, const DamageInfo& Hit)
{
    CBulletCtrl::OnOwnHit(Target, Result, Hit);

    if (Target.IsDead() || HasEnded() || (Result.Has(DamageResult_None) && m_Row.m_Gift == 0))
    {
        return;
    }

    if (m_Row.m_Gift != 0)
    {
        capgras::NotBuilt(0x140321FE0, "bullets that heal or give something");
    }

    const CMatrix Place = GetTouchedPlace(Target, Result.m_Ball, m_LastMatrices[m_NextMatrix].GetColumn(tp::K_MATH::kTranslationColumn));
    const CVector Middle = Place.GetColumn(tp::K_MATH::kTranslationColumn);
    const auto Show = [&Place, &Middle](const BulletEffect& Effect, const BulletSound& Sound)
    {
        ShowEffect(Effect.m_Number, Effect.m_Scale, Effect.m_Color, Place);
        PlaySound(Sound, Middle);
    };

    if (Result.Has(DamageResult_Life))
    {
        Show(m_Look.m_Hurts, m_Row.m_Hurts);
    }
    else if (Result.Has(DamageResult_GuardHeld))
    {
        Show(m_Look.m_GuardHeld, m_Row.m_GuardHeld);
    }
    else if (Result.Has(DamageResult_GuardEmpty))
    {
        Show(m_Look.m_GuardBroken, m_Row.m_GuardBroken);
    }

    if (m_MoreTargets >= 0 && --m_MoreTargets < 0)
    {
        End();
    }
}

void CNormalBullet::OnEnd(void)
{
    if (m_bHasExpired)
    {
        const CMatrix Place = GetWaistMatrix();

        ShowEffect(m_Look.m_Expires.m_Number, m_Look.m_Expires.m_Scale, m_Look.m_Expires.m_Color, Place);
        PlaySound(m_Row.m_Expires, Place.GetColumn(tp::K_MATH::kTranslationColumn));
    }
}
