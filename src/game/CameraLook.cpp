#include "game/CameraLook.h"

#include "game/CActorModelBase.h"
#include "game/ScriptNatives.h"

#include <algorithm>
#include <cmath>
#include <numbers>

using tp::K_MATH::CVector;

static constexpr float kPi = std::numbers::pi_v<float>;
static constexpr float kRadiansPerDegree = kPi / 180.0f;

/** @brief 0x1406492B0 (read). */
static float GetShorterWay(float From, float To) noexcept
{
    const float Way = To - From;

    return std::fabs(Way) < kPi ? Way : Way - std::copysign(2.0f * kPi, Way);
}

/** @brief As retail adds them: only a sum that goes backwards is kept within half a turn. */
static float AddAngle(float Angle, float More) noexcept { return More >= 0.0f ? Angle + More : GetShorterWay(-More, Angle); }

/** @brief Where a value is between two others: 0 to 1. 0x140621DF0 (read). */
static float GetPart(float Value, float From, float To) noexcept
{
    return From == To ? 1.0f : (std::clamp(Value, From, To) - From) / (To - From);
}

static float Pick(const CameraLookParam::ByWay& Param, float Way) noexcept
{
    return std::lerp(Param.m_Least, Param.m_Most, GetPart(std::fabs(Way), Param.m_Range[0], Param.m_Range[1]));
}

/** @brief Without a range the greater one counts. */
static float PickSpeed(const float (&Speed)[2], const float (&Range)[2], float Way) noexcept
{
    return Range[0] > 0.0f && Range[1] > 0.0f ? std::lerp(Speed[0], Speed[1], GetPart(std::fabs(Way), Range[0], Range[1])) : Speed[1];
}

void CameraLook::Clear(void) noexcept
{
    m_bIsOn = false;
    m_bIsBeside = false;
    m_bIsLevel = false;
    m_bIsNearlyBeside = false;
    m_bIsNearlyLevel = false;
    m_Seconds = 0.0f;
    m_WaitedSeconds = 0.0f;
    m_Target = {};
    m_pParam = nullptr;
}

void CameraLook::Set(const CameraLookParam& Param, const LookTarget& Target, const CVector& Offset) noexcept
{
    m_pParam = &Param;
    Retarget(Target, Offset);
}

void CameraLook::Retarget(const LookTarget& Target, const CVector& Offset) noexcept
{
    m_Target = Target;
    m_Offset = Offset;
}

/** @brief Where the target is, without any offset: a place on its model by slot 194, or a point to aim at by slot 87. */
static CVector FindPlace(const CActor& Who, const LookTarget& Target)
{
    const auto* const pModel = Target.m_bIsPart ? dynamic_cast<const CActorModelBase*>(&Who) : nullptr;

    return pModel != nullptr ? script_natives::GetPlaceOf(*pModel, Target.m_Ball).GetColumn(tp::K_MATH::kTranslationColumn)
                             : Who.GetAimPoint(Target.m_Ball);
}

void CameraLook::Begin(bool IsAgain) noexcept
{
    m_bIsBeside = false;
    m_bIsLevel = false;
    m_bIsNearlyBeside = false;
    m_bIsNearlyLevel = false;
    m_Seconds = IsAgain ? m_Seconds : 0.0f;
    m_WaitedSeconds = 0.0f;
    m_bIsOn = true;
}

CameraLook::Angles CameraLook::GetWay(const Angles& From, const Angles& To) noexcept
{
    return { GetShorterWay(From.m_Pitch, To.m_Pitch), GetShorterWay(From.m_Yaw, To.m_Yaw) };
}

float CameraLook::LimitPitch(float Pitch) const noexcept
{
    static constexpr float kNoLimit = 3.14059f; // 0x140AE4F44, almost half a turn

    const float Lowest = m_pParam->m_LowestPitch * kRadiansPerDegree;
    const float Highest = m_pParam->m_HighestPitch * kRadiansPerDegree;
    Pitch = std::fabs(Lowest) < kNoLimit ? std::max(Pitch, Lowest) : Pitch;

    return std::fabs(Highest) < kNoLimit ? std::min(Pitch, Highest) : Pitch;
}

bool CameraLook::Measure(const View& From) noexcept
{
    static constexpr float kLevel = 1.5f * kRadiansPerDegree; // 0x140C82464

    const CameraLookParam& Param = *m_pParam;
    CVector Way;

    if (m_Target.m_Place)
    {
        // Retail adds the offset to the place once more in every frame. No script gives one.
        Way = *m_Target.m_Place + m_Offset - From.m_Place;
    }
    else if (const CActor* const pTarget = CActor::Find(m_Target.m_Actor))
    {
        const CVector Offset = CVector{ Param.m_Offset[0], Param.m_Offset[1], Param.m_Offset[2] } + m_Offset;
        Way = FindPlace(*pTarget, m_Target) + (tp::K_MATH::Transform(pTarget->GetMatrix(), Offset) - pTarget->GetPosition()) - From.m_Place;
    }
    else
    {
        return false;
    }

    if (tp::K_MATH::GetLength(Way) <= 0.0f)
    {
        return true;
    }

    m_Distance = tp::K_MATH::GetLength(Way);
    const CVector Direction = Way * (1.0f / m_Distance);
    m_Steepness = std::fabs(Direction.m_Y);
    m_FlatDistance = std::hypot(Way.m_X, Way.m_Z);
    m_ToTarget.m_Pitch = LimitPitch(-std::asin(std::clamp(Direction.m_Y, -1.0f, 1.0f)));
    m_ToTarget.m_Yaw = std::atan2(Direction.m_X, Direction.m_Z);
    m_Left = GetWay(From.m_Angles, m_ToTarget);

    // To the side: the target stays at the edge of the middle, on the side on which it is.
    const float Beside =
        std::lerp(Param.m_BesideNear, Param.m_BesideFar, GetPart(m_Distance, Param.m_BesideRange[0], Param.m_BesideRange[1]));
    m_Beside.SetTarget(m_Left.m_Yaw > 0.0f ? -Beside : Beside);
    const bool IsBeside = std::fabs(m_Left.m_Yaw) < Beside;
    const bool Turns = !IsBeside || Param.m_bGoesOnBeside != 0;
    m_bIsBeside |= IsBeside;
    m_Goal.m_Yaw = Turns ? AddAngle(m_ToTarget.m_Yaw, m_Beside.Get()) : From.m_Angles.m_Yaw;
    m_bIsNearlyBeside |= std::fabs(m_Left.m_Yaw) < Beside + Param.m_NearlyThere;

    // Up and down: so many degrees over it, but not for less than a degree and a half.
    const bool HasRange = Param.m_OverRange[0] > 0.0f && Param.m_OverRange[1] > 0.0f;
    const float Over =
        std::lerp(Param.m_Over[0], Param.m_Over[1], HasRange ? GetPart(m_Distance, Param.m_OverRange[0], Param.m_OverRange[1]) : 1.0f);
    const float Pitch = AddAngle(m_ToTarget.m_Pitch, Over * kRadiansPerDegree);
    const bool IsLevel = std::fabs(GetShorterWay(From.m_Angles.m_Pitch, Pitch)) < kLevel;
    m_bIsLevel |= IsLevel;
    m_bHasLevelled = IsLevel;
    m_Goal.m_Pitch = LimitPitch(IsLevel ? From.m_Angles.m_Pitch : Pitch);

    // Retail adds degrees to radians here, so that this is true almost always.
    m_bIsNearlyLevel |= std::fabs(m_Left.m_Pitch) < Over + Param.m_NearlyThere;

    m_LeftToGoal = GetWay(From.m_Angles, m_Goal);
    m_YawRate.SetTarget(IsBeside && Turns ? Param.m_YawRateBeside : Pick(Param.m_YawRate, m_LeftToGoal.m_Yaw));
    m_PitchRate.SetTarget(Pick(Param.m_PitchRate, m_LeftToGoal.m_Pitch));

    return true;
}

bool CameraLook::MayBegin(void) const noexcept
{
    const CameraLookParam& Param = *m_pParam;

    if (Param.m_FarthestAtStart > 0.0f && m_Distance > Param.m_FarthestAtStart)
    {
        return false;
    }

    // As it is written there, with the sign: a way to the other side is never enough.
    return Param.m_LeastYawAtStart <= 0.0f || Param.m_LeastPitchAtStart <= 0.0f ||
           (m_Left.m_Yaw >= Param.m_LeastYawAtStart * kRadiansPerDegree && m_Left.m_Pitch >= Param.m_LeastPitchAtStart * kRadiansPerDegree);
}

bool CameraLook::IsOver(void) const noexcept
{
    const CameraLookParam& Param = *m_pParam;
    const bool IsThere = m_bIsBeside && m_bIsLevel;

    if (Param.m_bLastsUntilThere != 0 && !IsThere)
    {
        return false;
    }

    return (Param.m_EndsAfter > 0.0f && m_Seconds >= Param.m_EndsAfter) || (Param.m_EndsFrom > 0.0f && m_Distance >= Param.m_EndsFrom) ||
           (Param.m_bEndsThere != 0 && IsThere) ||
           (Param.m_EndsYaw > 0.0f && std::fabs(m_Left.m_Yaw) > Param.m_EndsYaw * kRadiansPerDegree);
}

void CameraLook::UpdateRates(float Seconds) noexcept
{
    m_YawRate.Update(Seconds);
    m_PitchRate.Update(Seconds);
    m_Beside.Update(Seconds);
}

void CameraLook::SetRatesNow(void) noexcept
{
    m_YawRate.Set(m_YawRate.GetTarget());
    m_PitchRate.Set(m_PitchRate.GetTarget());
    m_Beside.Set(m_Beside.GetTarget());
}

float CameraLook::GetYawSpeed(void) const noexcept
{
    static constexpr float kSteep = 0.8f; // from here on it turns more slowly, up to not at all
    static constexpr float kSteepest = 0.99999f;

    const CameraLookParam& Param = *m_pParam;
    const float Left = std::fabs(m_LeftToGoal.m_Yaw);
    float Speed = PickSpeed(Param.m_YawSpeed, Param.m_YawSpeedRange, Left);

    if (m_Steepness > kSteep)
    {
        Speed *= 1.0f - (m_Steepness - kSteep) / (kSteepest - kSteep);
    }

    if (Param.m_FarFactor > 0.0f && Param.m_FarRange[0] > 0.0f && Param.m_FarRange[1] > 0.0f)
    {
        const float Far = GetPart(Left, Param.m_FarRange[0] * kRadiansPerDegree, Param.m_FarRange[1] * kRadiansPerDegree);
        Speed *= 1.0f - Far * (1.0f - Param.m_FarFactor);
    }

    return Speed;
}

float CameraLook::GetPitchSpeed(void) const noexcept
{
    return PickSpeed(m_pParam->m_PitchSpeed, m_pParam->m_PitchSpeedRange, m_LeftToGoal.m_Pitch);
}

std::optional<float> CameraLook::GetMoreDistance(float Usual) const noexcept
{
    static constexpr float kNothing = 0.01f; // metres
    static constexpr float kNearest = 0.1f;

    const CameraLookParam& Param = *m_pParam;
    const float Flat = std::max(m_FlatDistance, kNearest);
    const auto GetMore = [Usual](float Distance, float More) { return Distance > 0.0f ? Distance - Usual : More; };

    if ((Param.m_NearDistance > 0.0f || std::fabs(Param.m_NearMore) > kNothing) && Param.m_NearBegin > 0.0f && Param.m_NearEnd > 0.0f &&
        Param.m_NearBegin > Flat)
    {
        return (1.0f - GetPart(Flat, Param.m_NearEnd, Param.m_NearBegin)) * GetMore(Param.m_NearDistance, Param.m_NearMore);
    }

    if ((Param.m_FarDistance > 0.0f || std::fabs(Param.m_FarMore) > kNothing) && Param.m_FarBegin > 0.0f && Param.m_FarEnd > 0.0f &&
        Flat > Param.m_FarBegin)
    {
        return GetPart(Flat, Param.m_FarBegin, Param.m_FarEnd) * GetMore(Param.m_FarDistance, Param.m_FarMore);
    }

    return {};
}

LerpOption CameraLook::GetStartOption(bool IsAgain, const LerpOption* pOther) const noexcept
{
    static constexpr float kUsualRate = 0.1f;

    if (IsAgain || m_pParam->m_StartSeconds < 0.0f)
    {
        return LerpOption::ByRate(kUsualRate);
    }

    if (pOther != nullptr && pOther->m_Seconds >= 0.0f)
    {
        return *pOther;
    }

    LerpOption Option;
    Option.m_bByRate = false;
    Option.m_Seconds = m_pParam->m_StartSeconds;
    Option.m_Curve = m_pParam->m_StartCurve;
    Option.m_HandOver = m_pParam->m_StartHandOver;
    Option.m_Rate = m_pParam->m_StartRate;

    return Option;
}
