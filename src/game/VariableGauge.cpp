#include "game/VariableGauge.h"

#include <algorithm>
#include <cmath>
#include <utility>

// The numbers of the constructors 0x1400B6A30, 0x1400B6FB0 and 0x1400B4580, and of 0x1400B6BA0 and 0x1400B71B0 (read).
const VariableGauge::Spec VariableGauge::kPlayerLife = { 2.0f, 1.0f, 0.8f, 0.3f, 0.24f, true };
const VariableGauge::Spec VariableGauge::kPlayerMagic = { 0.5f, 1.0f, 0.5f, -1.0f, 0.2f, false };
const VariableGauge::Spec VariableGauge::kBossLife = { 3.0f, 1.0f, 2.0f, 0.2f, 1.0f, true };

void VariableGauge::Open(void)
{
    if (std::exchange(m_bIsOpen, true))
    {
        return;
    }

    m_Widget.Open();
    m_Length = 1.0f;
    m_Share = 1.0f;
    m_bIsNew = true;
    m_bAwaitsDamage = false;
    m_bAwaitsRecovery = false;
}

void VariableGauge::Close(void)
{
    if (std::exchange(m_bIsOpen, false))
    {
        m_Widget.Close();
    }
}

float VariableGauge::GetLengthFor(float LevelShare) const noexcept
{
    return std::clamp(m_Spec.m_LeastLength + (1.0f - m_Spec.m_LeastLength) * LevelShare, 0.0f, 1.0f);
}

void VariableGauge::Update(float DeltaSeconds, float Share, float LevelShare)
{
    if (!m_bIsOpen && !m_Widget.IsOpen())
    {
        return;
    }

    static constexpr float kLeastChange = 0.00001f; // 0x1400B5E40

    const float NewShare = std::clamp(Share, 0.0f, 1.0f);
    const float Shown = m_Widget.GetShare();
    const float OldShare = m_Share;
    const float NewLength = GetLengthFor(LevelShare);
    const float OldLength = std::exchange(m_Length, NewLength);
    bool AtOnce = m_bIsNew;

    if (OldLength != NewLength)
    {
        // What the bar shows would be longer than the whole bar.
        AtOnce = AtOnce || OldLength / NewLength * Shown > 1.0f;
        m_Widget.SetLength(NewLength);
    }

    const bool IsMoving = std::abs(Shown - NewShare) > kLeastChange || AtOnce;

    if (IsMoving)
    {
        Set(NewShare, AtOnce);
    }

    if (m_Spec.m_IsLife)
    {
        if (IsMoving || IsInDanger())
        {
            ShowState();
        }

        ShowChange(OldShare, OldLength != NewLength);
    }
    else
    {
        FollowLoss();
    }

    m_bIsNew = false;
    m_Widget.Update(DeltaSeconds);
}

/** @brief Sets both bars on their way. 0x1400BE600 (read). */
void VariableGauge::Set(float Share, bool AtOnce) noexcept
{
    static constexpr float kLeastLagSeconds = 0.1f;
    static constexpr float kNearEnough = 0.01f;

    GaugeMotion& Bar = m_Widget.GetBar();
    GaugeMotion& Lag = m_Widget.GetLag();
    const float Shown = Bar.m_Value / m_Length;
    const float Target = m_Length * Share;

    if (!AtOnce && Bar.m_To == Target)
    {
        return;
    }

    // Life that is lost is gone at once, life that comes back needs its time.
    const bool IsLoss = Shown > Share;
    const float Way = std::abs(Shown - Share);
    const float RiseSeconds = AtOnce || IsLoss ? 0.0f : Way * m_Spec.m_RiseSeconds;
    Bar.m_From = m_Length * Shown;
    Bar.m_To = Target;
    Bar.m_Start = 0.0f;
    Bar.m_End = RiseSeconds;
    Bar.m_Seconds = 0.0f;

    // The one behind: another loss while it is on its way only moves its end.
    const float LagSeconds = std::max(IsLoss ? Way * m_Spec.m_LagSeconds : RiseSeconds, std::min(kLeastLagSeconds, m_Spec.m_LagSeconds));
    const float Delay = IsLoss && !AtOnce ? m_Spec.m_LagDelay : 0.0f;
    const bool IsOnItsWay = Lag.m_Seconds > 0.0f && Lag.m_Seconds <= Lag.m_End;
    Lag.m_From = Lag.m_Value;
    Lag.m_To = Target;

    if (!IsOnItsWay && std::abs(Target - Lag.m_Value) >= kNearEnough)
    {
        Lag.m_Start = Delay;
        Lag.m_End = AtOnce ? 0.0f : LagSeconds + Delay;
        Lag.m_Seconds = 0.0f;
    }

    m_Share = Share;
}

/** @brief The magic's bar behind, which follows without waiting when nothing else moves it. The end of 0x1400B64F0 (read). */
void VariableGauge::FollowLoss(void) noexcept
{
    GaugeMotion& Lag = m_Widget.GetLag();
    const float Target = m_Share * m_Length;
    const bool IsOnItsWay = Lag.m_Seconds > Lag.m_Start && Lag.m_Seconds <= Lag.m_End;

    if (IsOnItsWay || Lag.m_Value <= Target)
    {
        return;
    }

    Lag.m_From = Lag.m_Value;
    Lag.m_To = Target;
    Lag.m_Start = 0.0f;
    Lag.m_End = (Lag.m_Value - Target) * m_Spec.m_LagSeconds;
    Lag.m_Seconds = 0.0f;
}

/** @brief Blows and recovery. 0x1400B7F70 (read). */
void VariableGauge::ShowChange(float OldShare, bool HasGrown)
{
    static constexpr float kLeastRecovery = 0.02f; // 0x140AC24C8

    const bool HasRecovered = HasGrown || m_Share - OldShare >= kLeastRecovery;

    if (!m_bIsNew && HasRecovered)
    {
        m_bAwaitsDamage = false;
        m_bAwaitsRecovery = true;
    }
    else if (!m_bIsNew && m_Share < OldShare)
    {
        m_Widget.PlayDamage();
        m_bAwaitsDamage = true;
        m_bAwaitsRecovery = false;
    }

    if (m_bAwaitsDamage && !m_Widget.IsInDamage())
    {
        m_bAwaitsDamage = false;
        ShowState();
    }

    if (std::exchange(m_bAwaitsRecovery, false))
    {
        if (m_Widget.IsRecovering())
        {
            ShowState();
        }
        else
        {
            m_Widget.PlayRecovery();
        }
    }
}

/** @brief 0x1400B5D60 and 0x1400B6390 (read). */
void VariableGauge::ShowState(void)
{
    if (!IsInDanger())
    {
        m_Widget.PlayFine();
    }
    else if (!m_Widget.IsInDanger())
    {
        m_Widget.PlayDanger();
    }
}
