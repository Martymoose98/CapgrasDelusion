#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>

#include "game/ActorPlayable.h"
#include "game/CSnowCamera.h"

using tp::K_MATH::CVector;

static constexpr float kEndRate = 0.1f;
static constexpr const char* kLockOnRow = "lock_on";

/** @brief Its rows are searched by their names: 0x140652950 (read), which keeps them in a map by the names' hashes. */
const CameraLookParam* CSnowCamera::FindLookParam(std::string_view Name) const noexcept
{
    const std::span Rows(m_pParam->m_Looks.Get(), m_pParam->m_LookCount);
    const auto Found = std::find_if(Rows.begin(), Rows.end(), [Name](const CameraLookParam& Row) { return Name == Row.m_Name.Get(); });

    return Found != Rows.end() ? &*Found : nullptr;
}

/** @brief 0x140653290 (read) for the lock-on. Not built: a map that is seen from above allows it at any distance (+0xCAF8). */
bool CSnowCamera::MayLockOn(const snow::ActorActionBody& Actor) const noexcept
{
    const auto* const pPlayer = dynamic_cast<const snow::ActorPlayable*>(&Actor);

    return IsWithinLimits() && (pPlayer == nullptr || pPlayer->GetShootingMode() == 0);
}

/**
 * @brief Whether the camera has somebody to keep an eye on, and it is the one of before. 0x14065A490 (read) for the lock-on. Not built: the
 * other rows for a map that is seen from above, and for two large enemies (lock_on_top_view, lock_on_kanirobo, lock_on_jackh).
 * @param Starts it may only begin
 */
bool CSnowCamera::KeepLockOn(snow::ActorActionBody& Actor, bool Starts) noexcept
{
    CameraLook& Look = m_Looks[Look_LockOn];

    if ((Starts && Look.m_bIsOn) || !MayLockOn(Actor))
    {
        return false;
    }

    const std::optional<LookTarget> Target = Actor.GetLockedTarget();

    if (!Target || CActor::Find(Target->m_Actor) == nullptr)
    {
        EndLook(Actor, Look_LockOn, LerpOption::ByRate(kEndRate), false);

        return false;
    }

    if (Starts || !(*Target == Look.GetTarget()))
    {
        Look.Clear();
        StartLook(Actor, Look_LockOn, *Target, FindLookParam(kLockOnRow), false);
    }

    return Look.m_bIsOn;
}

/** @brief 0x1406545C0 and 0x140657E00 (read). Not built: what the look of a script (4) needs besides. */
void CSnowCamera::StartLook(snow::ActorActionBody& Actor, LookNumber Number, const LookTarget& Target, const CameraLookParam* pParam,
                            bool IsAgain) noexcept
{
    CameraLook& Look = m_Looks[Number];

    if (pParam == nullptr || std::any_of(m_Looks.begin() + Number + 1, m_Looks.end(), [](const CameraLook& Each) { return Each.m_bIsOn; }))
    {
        return;
    }

    Look.Set(*pParam, Target);
    MeasureLook(Number);

    if (!Look.MayBegin())
    {
        return;
    }

    const bool IsTimed = !IsAgain && pParam->m_StartSeconds > 0.0f;

    for (size_t Other = 0; Other < kLooks; ++Other)
    {
        if (Other != Number)
        {
            EndLook(Actor, static_cast<LookNumber>(Other), LerpOption::ByRate(IsTimed ? 1.0f : kEndRate), false);
        }
    }

    Look.Begin(IsAgain);
    SetLookSpeeds(Number, 1.0f);
    TurnBoth(GetTurner(Number), Look.m_Goal, Look.GetStartOption(IsAgain), pParam->m_bEndsThere != 0,
             pParam->m_bHandsDoNotEnd == 0 && pParam->m_bHoldsHandsOnceThere == 0, IsTimed);
    Look.SetRatesNow();
    SetLookRates(Number, 1.0f);
}

/** @brief 0x140658620 (read). @param TellsPlayer who then has nobody locked any more, if that was the look that ends */
void CSnowCamera::EndLook(snow::ActorActionBody& Actor, LookNumber Number, const LerpOption& Option, bool TellsPlayer) noexcept
{
    CameraLook& Look = m_Looks[Number];
    Turner& Turns = m_Turners[GetTurner(Number)];
    const bool WasOn = Look.m_bIsOn;

    Turns.m_Yaw.End(Option);
    Turns.m_Pitch.End(Option);
    Look.Clear();

    if (TellsPlayer && WasOn && Number == Look_LockOn)
    {
        Actor.Unlock();
    }
}

/** @brief The rest of 0x140659920 (read): what goes from the measuring to the hands and to the turner. */
void CSnowCamera::MeasureLook(LookNumber Number) noexcept
{
    CameraLook& Look = m_Looks[Number];
    Turner& Turns = m_Turners[GetTurner(Number)];

    if (!Look.Measure({ m_Wanted, { m_Pitch, m_Yaw } }))
    {
        return;
    }

    if (Look.m_bHasLevelled && Turns.m_Pitch.m_bIsStarting)
    {
        // No need to go on with the first way there.
        Turns.m_Pitch.m_bIsStarting = false;
        Turns.m_Pitch.m_Angle.Start(Turns.m_Pitch.m_Angle.Get(), Turns.m_Pitch.m_Angle.GetTarget(),
                                    LerpOption::ByRate(Look.m_PitchRate.Get()));
    }

    const CameraLookParam& Param = Look.GetParam();
    const bool IsNearlyThere = Look.m_bIsNearlyBeside && Look.m_bIsNearlyLevel;
    const bool HoldsHands = Param.m_bHoldsHands != 0 || (Param.m_bHoldsHandsOnceThere != 0 && !IsNearlyThere);

    m_HandsRate = HoldsHands ? 0.0f : m_HandsRate;
    Turns.m_Yaw.m_bEndsByHand = !HoldsHands && Param.m_bHandsDoNotEnd == 0;
    Turns.m_Pitch.m_bEndsByHand = Turns.m_Yaw.m_bEndsByHand;
}

/** @brief 0x140656040 (read): only while it turns. */
void CSnowCamera::SetLookSpeeds(LookNumber Number, float Factor) noexcept
{
    Turner& Turns = m_Turners[GetTurner(Number)];

    if (Turns.IsOn())
    {
        const float Yaw = m_Looks[Number].GetYawSpeed() * Factor;
        const float Pitch = m_Looks[Number].GetPitchSpeed() * Factor;
        Turns.m_Yaw.m_MostSpeed = Yaw >= 0.0f ? Yaw : Turns.m_Yaw.m_MostSpeed;
        Turns.m_Pitch.m_MostSpeed = Pitch >= 0.0f ? Pitch : Turns.m_Pitch.m_MostSpeed;
    }
}

/** @brief 0x140655F40 (read), the same. */
void CSnowCamera::SetLookRates(LookNumber Number, float Factor) noexcept
{
    Turner& Turns = m_Turners[GetTurner(Number)];

    if (Turns.IsOn())
    {
        Turns.m_Yaw.m_Angle.SetRate(m_Looks[Number].m_YawRate.Get() * Factor);
        Turns.m_Pitch.m_Angle.SetRate(m_Looks[Number].m_PitchRate.Get() * Factor);
    }
}

/** @brief 0x140584920 (read): both axes at once. */
void CSnowCamera::TurnBoth(TurnerNumber Number, const CameraLook::Angles& Goal, const LerpOption& Option, bool EndsThere, bool EndsByHand,
                           bool AtOnce) noexcept
{
    if (!ClaimTurner(Number, EndsByHand, AtOnce, AtOnce))
    {
        return;
    }

    Turner& Turns = m_Turners[Number];

    if (!Option.TakesTime())
    {
        m_Yaw = Goal.m_Yaw;
        m_Pitch = Goal.m_Pitch;
        Turns.m_Yaw.Stop();
        Turns.m_Pitch.Stop();

        return;
    }

    Turns.m_Yaw.Start(m_Yaw, Goal.m_Yaw, Option, EndsByHand, EndsThere);
    Turns.m_Pitch.Start(m_Pitch, Goal.m_Pitch, Option, EndsByHand, EndsThere);
}

bool CSnowCamera::IsHeldByLook(void) const noexcept
{
    return std::any_of(m_Looks.begin(), m_Looks.end(),
                       [](const CameraLook& Each) { return Each.m_bIsOn && Each.GetParam().m_bIgnoresScripts != 0; });
}

float CSnowCamera::GetLookFactor(void) const noexcept
{
    const auto& Steps = m_pParam->m_Options.m_LockOnStrength;

    return Steps[std::clamp(m_Settings.m_LockOnStrength - 1, 0, CameraOptionTables::kSteps - 1)];
}

/** @brief A look that is on, in this frame: the middle of 0x14064F630 (read). */
void CSnowCamera::UpdateLook(snow::ActorActionBody& Actor, LookNumber Number, float Seconds, bool& SetsDistance) noexcept
{
    CameraLook& Look = m_Looks[Number];
    Turner& Turns = m_Turners[GetTurner(Number)];

    if (!KeepLockOn(Actor, false))
    {
        EndLook(Actor, Number, LerpOption::ByRate(kEndRate), true);

        return;
    }

    MeasureLook(Number);
    Look.UpdateRates(Seconds);

    // Options may take all its strength away.
    const float Factor = GetLookFactor();

    if (Factor <= 0.0f && Turns.IsOn())
    {
        Turns.m_Yaw.Stop();
        Turns.m_Pitch.Stop();
    }

    const std::optional<float> More = !SetsDistance && Factor > 0.0f ? Look.GetMoreDistance(m_Distance.Get(kLookLayer)) : std::nullopt;

    if (More)
    {
        m_Distance.Start(kLookLayer, *More, LerpOption::ByRate(Look.GetParam().m_DistanceRate));
        SetsDistance = true;
    }

    Look.m_Seconds += Seconds;

    if (Turns.IsOn() && Factor > 0.0f)
    {
        Look.m_WaitedSeconds = 0.0f;

        if (Look.IsOver())
        {
            EndLook(Actor, Number, LerpOption::ByRate(0.0f), true);

            return;
        }

        Look.m_Seconds = Look.GetParam().m_EndsAfter > 0.0f ? Look.m_Seconds : 0.0f;
        SetLookSpeeds(Number, Factor);
        SetLookRates(Number, Factor);
        Turns.m_Yaw.m_Angle.SetTarget(Look.m_Goal.m_Yaw);
        Turns.m_Pitch.m_Angle.SetTarget(Look.m_Goal.m_Pitch);

        return;
    }

    // Something else has ended its turning. That of a lock-on does not begin again by itself: 0x140650188 lets only the other looks.
    if (Look.GetParam().m_AgainAfter <= 0.0f || Look.IsOver())
    {
        EndLook(Actor, Number, LerpOption::ByRate(0.0f), false);
    }
}

void CSnowCamera::UpdateLooks(snow::ActorActionBody& Actor, float Seconds) noexcept
{
    m_HandsRate = 1.0f;
    KeepLockOn(Actor, true);

    bool SetsDistance = false;

    for (size_t Index = kLooks; Index-- > 0;)
    {
        const auto Number = static_cast<LookNumber>(Index);

        if (m_Looks[Number].m_bIsOn)
        {
            UpdateLook(Actor, Number, Seconds, SetsDistance);
        }
        else
        {
            m_Turners[GetTurner(Number)].m_Yaw.Stop();
            m_Turners[GetTurner(Number)].m_Pitch.Stop();
        }
    }

    if (!SetsDistance)
    {
        m_Distance.End(kLookLayer, LerpOption::ByRate(kEndRate));
    }
}
