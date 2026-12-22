#include "game/BlackLance.h"

#include <numbers>

#include "game/ActionDamage.h"
#include "game/BulletMan.h"
#include "game/CollisionWorld.h"
#include "game/DamageMan.h"
#include "game/SnowEffectMan.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

namespace snow
{

static constexpr size_t kStagnation = 0; // the places of m_Effects
static constexpr size_t kLance = 1;
static constexpr size_t kTrail = 2;

BlackLance::BlackLance(const BlackLanceSpec& Spec, const AttackStrength& Strength) noexcept : m_Spec(Spec), m_Strength(Strength)
{
    static constexpr float kWaiting = 40.0f; // seconds, and it is kept at one while it waits

    m_Seconds = kWaiting;
    m_Speed = Spec.m_Speed / kFramesPerSecond;
}

CMatrix BlackLance::GetEffectPlace(void) const noexcept
{
    return BulletMan::TurnAbout(m_Matrix, tp::K_MATH::kUpColumn, std::numbers::pi_v<float>);
}

bool BlackLance::Begin(void)
{
    static constexpr uint32_t kAppears = 5111;

    SnowEffectMan& Effects = SnowEffectMan::GetInstance();
    const CMatrix Place = GetEffectPlace();
    const CVector Middle = GetPosition();

    m_Effects[kStagnation] = Effects.Create("efP_blackSpearStagnation01", Place);
    m_Effects[kLance] = Effects.Create("efP_blackSpearBullet01", Place);
    CAudioMan::GetInstance().PlaySe(kAppears, &Middle);

    return CBulletCtrl::Begin();
}

void BlackLance::LetGo(void)
{
    static constexpr uint32_t kFlies = 5112;

    if (m_bIsLetGo)
    {
        return;
    }

    SnowEffectMan& Effects = SnowEffectMan::GetInstance();
    const CMatrix& Place = m_Matrix;
    const CVector Middle = GetPosition();

    m_Effects[kTrail] = Effects.Create("efP_blackSpearTrail01", Place);
    Effects.Create("efP_blackSpearMuzzle01", Place);
    CAudioMan::GetInstance().PlaySe(kFlies, &Middle);

    m_bIsLetGo = true;
    m_Seconds = m_Spec.m_Seconds;
    RenewBlow();
    CBulletCtrl::Begin();
}

uint32_t BlackLance::GetTargets(void) const noexcept
{
    static constexpr uint32_t kOfNobody = Kind_Player | Kind_Companion | Kind_Unknown10; // 22

    const CActor* const pShooter = GetMaster();

    return pShooter != nullptr ? pShooter->GetTargets() : kOfNobody;
}

void BlackLance::Move(float Seconds)
{
    static constexpr float kStaysAlive = 1.0f;

    if (m_bIsLetGo)
    {
        MoveStraight(Seconds);
    }
    else
    {
        m_Seconds = kStaysAlive;
    }
}

void BlackLance::AddHit(float /*Size*/)
{
    if (!m_bIsLetGo)
    {
        return;
    }

    DamageInfo Hit = ActionDamageObject::MakeHit(m_Spec.m_Hit, m_Strength);
    Hit.m_Matrix = GetWaistMatrix();
    Hit.m_Attacker = GetHandle();
    Hit.m_Reach = DamageInfo::Reach::Near;
    Hit.m_Blow = m_Blow;
    Hit.m_Point = GetWaist();
    Hit.m_Direction = m_Matrix.GetColumn(tp::K_MATH::kForwardColumn);
    Hit.m_Teams = GetTargets();
    DamageMan::GetInstance().Add(Hit);
}

void BlackLance::LastUpdate(float /*Seconds*/)
{
    const CMatrix Place = GetEffectPlace();

    for (const tp::effect_lib::CEffectHandle Effect : m_Effects)
    {
        if (tp::effect_lib::CEffect* const pEffect = SnowEffectMan::GetInstance().Find(Effect))
        {
            pEffect->SetTransform(Place);
        }
    }
}

void BlackLance::OnMeetLevel(const CollisionHit& Hit)
{
    static constexpr uint32_t kHitsWall = 5154;

    if (!m_bHasMetWall)
    {
        CMatrix Place = m_Matrix;
        Place.SetColumn(tp::K_MATH::kTranslationColumn, Hit.m_Point);

        m_bHasMetWall = true;
        SnowEffectMan::GetInstance().Create("efP_blackSpearWallHit01", Place);
        CAudioMan::GetInstance().PlaySe(kHitsWall, &Hit.m_Point);
    }

    End();
}

void BlackLance::OnOwnHit(CActor& Target, const DamageResult& Result, const DamageInfo& Hit)
{
    static constexpr uint32_t kHurts = 5200;

    CBulletCtrl::OnOwnHit(Target, Result, Hit);

    if (Result.Has(DamageResult_Life))
    {
        const bool HasBall = Result.m_Ball >= 0 && Result.m_Ball < Target.GetHitBallCount();
        const CVector Middle = Result.HasMetBody() ? Result.m_Touch.m_Point
                               : HasBall           ? Target.GetHitBallCenter(Result.m_Ball)
                                                   : Target.GetWaist();
        CMatrix Place = m_Matrix;
        Place.SetColumn(tp::K_MATH::kTranslationColumn, Middle);

        // 0x140575580 shows it (read at its callers).
        SnowEffectMan::GetInstance().Create("efP_blackSpearHit01", Place);
        CAudioMan::GetInstance().PlaySe(kHurts, &Middle);
    }
}

void BlackLance::OnEnd(void)
{
    if (!m_bHasMetWall)
    {
        SnowEffectMan::GetInstance().Create("efP_blackSpearVanish01", m_Matrix);
    }
}

} // namespace snow
