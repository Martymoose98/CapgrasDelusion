#include "game/CBulletCtrl.h"

#include <algorithm>

#include "game/CollisionWorld.h"
#include "game/DamageInfo.h"
#include "game/DamageMan.h"
#include "game/SnowEffectMan.h"

using tp::K_MATH::CVector;

CBulletCtrl::CBulletCtrl(void) noexcept { SetKind(kKind); }

CBulletCtrl::~CBulletCtrl(void) { StopEffects(); }

void CBulletCtrl::RenewBlow(void) noexcept { m_Blow = DamageMan::GetInstance().MakeBlow(m_Order.m_Kind); }

void CBulletCtrl::SetStart(const tp::K_MATH::CMatrix& Place) noexcept
{
    m_Matrix = Place;
    m_LastMatrices.fill(Place);
}

void CBulletCtrl::SetOrder(const BulletOrder& Order) noexcept
{
    m_Order = Order;
    RenewBlow();

    if (Order.m_Speed >= 0.0f)
    {
        m_Speed = GetWayPerFrame(Order.m_Speed);
    }

    if (Order.m_Seconds >= 0.0f)
    {
        m_Seconds = Order.m_Seconds;
    }
}

bool CBulletCtrl::Begin(void)
{
    m_LastPlace = GetWaist();

    return true;
}

void CBulletCtrl::MoveStraight(float Seconds) noexcept
{
    SetWay(m_Matrix.GetColumn(tp::K_MATH::kForwardColumn) * (m_Speed * Seconds * kFramesPerSecond));
}

bool CBulletCtrl::Fly(float Seconds)
{
    static constexpr int32_t kFramesAfterEnd = 3;

    ExecuteFirst(Seconds);
    PrepareExecute(Seconds);

    if (m_EndFrames != 0)
    {
        return m_EndFrames++ < kFramesAfterEnd;
    }

    m_Seconds -= Seconds;

    if (m_Seconds <= 0.0f)
    {
        m_bHasExpired = true;
        End();

        return true;
    }

    Move(Seconds);

    return true;
}

bool CBulletCtrl::Update(float Seconds)
{
    // That slot 69 asks whether somebody lives is inferred.
    if (const CActor* const pAim = Find(m_Aim.m_Actor); pAim != nullptr && !pAim->IsAlive())
    {
        m_Aim = {};
    }

    if (m_Waiting > 0.0f)
    {
        m_Waiting = std::max(0.0f, m_Waiting - Seconds);

        if (m_Waiting <= 0.0f && !Begin())
        {
            End();
        }

        return true;
    }

    if (!Fly(Seconds))
    {
        return false;
    }

    if (m_EndFrames != 0)
    {
        return true;
    }

    if (HasWay())
    {
        MeetLevel();
        CAudioMan::GetInstance().SetPosition(m_FlyingSound, GetPosition());
        ApplyWay();
    }

    LastUpdate(Seconds);

    // What has met the level has hit for the last time.
    if (m_EndFrames == 0)
    {
        AddHit(m_Size);
    }

    return true;
}

/**
 * @brief Whether something is between the last place and the next one. In 0x140317640 and 0x140316630 (read). Not built: barriers that
 * others put up, and that the one who is met hears of it (slot 182).
 */
void CBulletCtrl::MeetLevel(void)
{
    const CVector From = m_LastPlace;
    const CVector To = GetWaist() + GetWay();
    const uint32_t Groups = (m_bMeetsWalls ? ToMask(CollisionGroup::Wall) : 0) | (m_bMeetsFloors ? ToMask(CollisionGroup::Floor) : 0) |
                            (m_bMeetsBoxes ? ToMask(CollisionGroup::Box) : 0);

    m_LastPlace = To;

    if (Groups == 0)
    {
        return;
    }

    const CollisionHit Hit = CollisionWorld::GetInstance().CheckLine(From, To, Groups);

    if (Hit.m_bHit)
    {
        SetPosition(Hit.m_Point);
        DropWay();
        OnMeetLevel(Hit);
    }
}

void CBulletCtrl::ApplyWay(void) noexcept
{
    CActor::ApplyWay();

    for (const tp::effect_lib::CEffectHandle Effect : m_Effects)
    {
        if (tp::effect_lib::CEffect* const pEffect = SnowEffectMan::GetInstance().Find(Effect))
        {
            pEffect->SetTransform(m_Matrix);
        }
    }
}

void CBulletCtrl::OnOwnHit(CActor& Target, const DamageResult& Result, const DamageInfo& Hit)
{
    // In 0x140321FE0 (read): the shooter hears of it as of a blow of its own.
    if (CActor* const pShooter = Find(m_Shooter); pShooter != nullptr && pShooter != this)
    {
        pShooter->OnOwnHit(Target, Result, Hit);
    }
}

void CBulletCtrl::End(void)
{
    if (m_EndFrames != 0)
    {
        return;
    }

    AddHit(m_Size);
    m_EndFrames = 1;
    StopEffects();
    OnEnd();
}

void CBulletCtrl::StopEffects(void) noexcept
{
    for (tp::effect_lib::CEffectHandle& Effect : m_Effects)
    {
        SnowEffectMan::GetInstance().Stop(Effect, false);
        Effect = {};
    }

    CAudioMan::GetInstance().Stop(m_FlyingSound, 0.0f);
    m_FlyingSound = {};
}
