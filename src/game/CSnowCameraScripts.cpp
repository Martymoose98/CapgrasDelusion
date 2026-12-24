#include <algorithm>
#include <cmath>
#include <numbers>

#include "game/ActorActionBody.h"
#include "game/CSnowCamera.h"

/** @brief What the scripts make of the camera behind the player. */

using tp::K_MATH::CVector;

static constexpr float kTurn = 2.0f * std::numbers::pi_v<float>;
static constexpr size_t kDistanceOfScript = 9; // the layer
static constexpr size_t kRateOfScript = 2;     // the same of the two rates

static float WrapAngle(float Angle) noexcept { return std::remainder(Angle, kTurn); }

void CSnowCamera::Settle(void)
{
    auto* const pActor = dynamic_cast<snow::ActorActionBody*>(CActor::Find(m_Followed));

    if (pActor == nullptr || !m_bHasStage)
    {
        return;
    }

    const auto SetToGoal = [](auto& Value) { Value.Set(Value.GetTarget()); };

    m_Distance.Settle();
    m_View.Settle();
    m_TargetOffset.Settle();
    m_FollowRate.Settle();
    m_FarthestLag.Settle();
    m_HeightRate.Settle();
    SetToGoal(m_HeightNear);
    SetToGoal(m_HeightFar);
    SetToGoal(m_Shoulder);
    SetToGoal(m_YawRange);
    SetToGoal(m_YawIntoRange);
    SetToGoal(m_LowestPitch);
    SetToGoal(m_HighestPitch);

    // Of those who turn it the one who goes before the others is right, for each axis.
    const auto Take = [this](Rotator Turner::* Axis, float& Angle)
    {
        for (size_t Number = kTurners; Number-- > 0;)
        {
            if (const Rotator& Each = m_Turners[Number].*Axis; Each.m_bIsOn)
            {
                Angle = WrapAngle(Each.m_Angle.GetTarget());
                break;
            }
        }
    };

    Take(&Turner::m_Yaw, m_Yaw);
    Take(&Turner::m_Pitch, m_Pitch);
    EndSwing(m_YawSwing, m_Turners[Turner_Swing].m_Yaw);
    EndSwing(m_PitchSwing, m_Turners[Turner_Swing].m_Pitch);

    for (size_t Number = 0; Number < kLooks; ++Number)
    {
        EndLook(*pActor, static_cast<LookNumber>(Number), LerpOption::ByRate(1.0f), false);
    }

    m_Turners.fill({});
    m_YawTurning.Stop();
    m_PitchTurning.Stop();

    UpdateDistance(0.0f);
    SetToGoal(m_LookedDistance);
    UpdateWanted(*pActor, 0.0f);
    m_Target = m_Wanted;
    m_Height.Set(m_Wanted.m_Y);
}

void CSnowCamera::TurnToAngles(float Yaw, float Pitch, const LerpOption& Option, bool EndsByHand)
{
    TurnBoth(Turner_Script, { Pitch, Yaw }, Option, true, EndsByHand, true);
}

void CSnowCamera::TurnTowards(const CVector& Place, float MoreYaw, float MorePitch, const LerpOption& Option, bool EndsByHand,
                              bool StopsHands)
{
    const CVector Way = Place - GetTarget();

    TurnBoth(Turner_Script, { WrapAngle(GetPitchOf(Way) + MorePitch), WrapAngle(GetYawOf(Way) + MoreYaw) }, Option, true, EndsByHand,
             StopsHands, true);
}

void CSnowCamera::BeginTowards(const CVector& Place, float MoreYaw, float MorePitch)
{
    BeginAgain();

    const CVector Way = Place - GetTarget();
    m_Yaw = WrapAngle(GetYawOf(Way) + MoreYaw);
    m_Pitch = WrapAngle(GetPitchOf(Way) + MorePitch);
    Settle();
}

void CSnowCamera::SetScriptDistance(float More, const LerpOption& Option) noexcept { m_Distance.Start(kDistanceOfScript, More, Option); }
void CSnowCamera::EndScriptDistance(const LerpOption& Option) noexcept { m_Distance.End(kDistanceOfScript, Option); }

void CSnowCamera::SetScriptFollowRate(float From, float To, const LerpOption& Option) noexcept
{
    static constexpr float kSame = 1e-5f;

    m_FollowRate.Start(kRateOfScript, To, Option);

    if (std::fabs(To - From) > kSame)
    {
        m_FollowRate.GetLerp(kRateOfScript).Start(std::clamp(From, 0.0f, 1.0f), std::clamp(To, 0.0f, 1.0f), Option);
    }
}

void CSnowCamera::EndScriptFollowRate(const LerpOption& Option) noexcept { m_FollowRate.End(kRateOfScript, Option); }
void CSnowCamera::SetScriptLag(float Farthest, const LerpOption& Option) noexcept { m_FarthestLag.Start(kRateOfScript, Farthest, Option); }
void CSnowCamera::EndScriptLag(const LerpOption& Option) noexcept { m_FarthestLag.End(kRateOfScript, Option); }

void CSnowCamera::ForgetScripts(void)
{
    m_ScriptHandsRates = { 1.0f, 1.0f };
    m_HighestTarget.reset();
    m_Farthest.reset();
    m_ScriptLook = {};

    const LerpOption AtOnce = LerpOption::ByRate(1.0f);
    EndScriptDistance(AtOnce);
    EndScriptFollowRate(AtOnce);
    EndScriptLag(AtOnce);
}
