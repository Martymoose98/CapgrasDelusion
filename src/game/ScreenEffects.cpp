#include "game/ScreenEffects.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "libtp/gx/KeptShare.h"
#include "libtp/math/VectorMath.h"

#include "game/BuddyTurn.h"

namespace snow
{

using tp::K_MATH::CVector;

ScreenEffects& ScreenEffects::GetInstance(void)
{
    static ScreenEffects s_Instance;

    return s_Instance;
}

/** @brief What falls to nothing in a straight line. */
static float GetFalling(float Value, float Time, float Seconds) noexcept
{
    return Seconds > 0.0f ? Value * std::clamp(1.0f - Time / Seconds, 0.0f, 1.0f) : Value;
}

void ScreenEffects::SetCameraBlurStrength(float Strength) noexcept
{
    if (m_bHasCameraBlur && !BuddyTurn::IsOn())
    {
        m_CameraStrength = Strength;
    }
}

void ScreenEffects::SetCameraBlur(float Seconds, float Strength, float Decay) noexcept
{
    if (BuddyTurn::IsOn())
    {
        return;
    }

    if (m_bCrossFades)
    {
        return;
    }

    m_bHasCameraBlur = true;
    m_CameraStrength = Strength;
    m_CameraRate = 1.0f - Decay;
    m_CameraSeconds = Seconds;
    m_CameraTime = 0.0f;
}

void ScreenEffects::SetCrossFade(float Seconds, float Strength) noexcept
{
    m_bHasCameraBlur = false;
    m_bCrossFades = Seconds > 0.0f;
    m_FadeStrength = Strength;
    m_FadeSeconds = Seconds;
    m_FadeTime = 0.0f;
}

void ScreenEffects::SetBlur(const CVector& Place, const Blur& Look, float Seconds) noexcept
{
    m_bHasBlur = true;
    m_bIsInWorld = false;
    m_bIsDirection = false;
    m_Place = Place;
    m_Blur = Look;
    m_BlurSeconds = Seconds;
    m_BlurTime = 0.0f;
}

void ScreenEffects::SetRadialBlur(const CVector& Place, const Blur& Look, float Seconds) noexcept
{
    SetBlur(Place, Look, Seconds);
    m_bIsInWorld = true;
}

void ScreenEffects::SetRadialBlurOnScreen(float X, float Y, const Blur& Look, float Seconds) noexcept
{
    SetBlur({ X, Y, 0.0f }, Look, Seconds);
}

void ScreenEffects::SetDirectionBlur(float Angle, const Blur& Look, float Seconds) noexcept
{
    SetBlur({ std::sin(Angle), std::cos(Angle), 0.0f }, Look, Seconds);
    m_bIsDirection = true;
}

void ScreenEffects::SetSteadyBlur(float X, float Y, const Blur& Look, bool IsDirection) noexcept
{
    SetBlur({ X, Y, 0.0f }, Look, 0.0f);
    m_bIsDirection = IsDirection;
}

float ScreenEffects::Swell::Get(float Time) const noexcept
{
    if (Time < m_Rise)
    {
        return Time / m_Rise * m_Value;
    }

    const float AfterStay = Time - m_Rise - m_Stay;

    if (AfterStay <= 0.0f)
    {
        return m_Value;
    }

    return AfterStay <= m_Fall ? (m_Fall - AfterStay) / m_Fall * m_Value : 0.0f;
}

void ScreenEffects::SetDiffusion(const Swell& BlendFactor, const Swell& Variance) noexcept
{
    m_bIsSoft = true;
    m_SoftBlend = BlendFactor;
    m_SoftVariance = Variance;
    m_SoftTime = 0.0f;
}

void ScreenEffects::SetLessColor(bool IsOn, float Factor) noexcept
{
    m_bHasLessColor = IsOn;
    m_ColorFactor = Factor;
}

void ScreenEffects::Update(float Seconds) noexcept
{
    static constexpr float kFaintest = 0.005f; // 0x14035B290

    if (m_bHasCameraBlur && (m_CameraTime += Seconds) > m_CameraSeconds)
    {
        // Retail takes the part away once a frame, however long that is.
        m_bHasCameraBlur = m_CameraStrength > kFaintest;
        m_CameraStrength *= tp::gx::GetKeptShare(m_CameraRate, Seconds);
    }

    if (m_bHasBlur && m_BlurSeconds > 0.0f)
    {
        m_BlurTime += Seconds;
        m_bHasBlur = m_BlurTime <= m_BlurSeconds;
    }

    if (m_bCrossFades)
    {
        m_FadeTime += Seconds;
        m_bCrossFades = m_FadeTime <= m_FadeSeconds;
    }

    if (m_bIsSoft)
    {
        m_SoftTime += Seconds;
        m_bIsSoft = m_SoftTime <= std::max(m_SoftBlend.GetLength(), m_SoftVariance.GetLength());
    }
}

/** @brief Where the picture shows a place of the world, 0 to 1; nothing for one behind the camera. 0x1403D0440 (read at its use). */
static std::optional<CVector> FindOnScreen(const CVector& Place, const tp::gx::PfxSettings& Settings) noexcept
{
    static constexpr float kHalf = 0.5f;

    const CVector Seen = tp::K_MATH::Transform(Settings.m_View, Place);
    const float (&Down)[4] = Settings.m_Projection.m_Rows[3];
    const float Divisor = Down[0] * Seen.m_X + Down[1] * Seen.m_Y + Down[2] * Seen.m_Z + Down[3];

    if (Divisor <= 0.0f)
    {
        return std::nullopt;
    }

    const CVector Clip = tp::K_MATH::Transform(Settings.m_Projection, Seen);

    return CVector{ kHalf + kHalf * Clip.m_X / Divisor, kHalf - kHalf * Clip.m_Y / Divisor, 0.0f };
}

void ScreenEffects::Fill(tp::gx::PfxSettings& Settings) const noexcept
{
    Settings.m_FeedbackBlur = {};
    Settings.m_RadialBlur = {};
    Settings.m_Diffusion = {};

    if (m_bHasCameraBlur || m_bCrossFades)
    {
        Settings.m_FeedbackBlur.m_bEnabled = 1;
        Settings.m_FeedbackBlur.m_Strength = m_bHasCameraBlur ? m_CameraStrength : GetFalling(m_FadeStrength, m_FadeTime, m_FadeSeconds);
    }

    const std::optional<CVector> Center = m_bHasBlur && m_bIsInWorld ? FindOnScreen(m_Place, Settings) : m_Place;

    if (m_bHasBlur && Center)
    {
        tp::gx::RadialBlurSetting& Blur = Settings.m_RadialBlur;
        Blur.m_bEnabled = 1;
        Blur.m_bIsDirection = m_bIsDirection ? 1 : 0;
        Blur.m_Center[0] = Center->m_X;
        Blur.m_Center[1] = Center->m_Y;
        Blur.m_Length = m_Blur.m_Length;
        Blur.m_DistancePower = m_Blur.m_DistancePower;
        Blur.m_BlendFactor = GetFalling(m_Blur.m_Strength, m_BlurTime, m_BlurSeconds);
    }

    if (m_bIsSoft)
    {
        Settings.m_Diffusion.m_bEnabled = 1;
        Settings.m_Diffusion.m_BlendFactor = m_SoftBlend.Get(m_SoftTime);
        Settings.m_Diffusion.m_Variance = m_SoftVariance.Get(m_SoftTime);
    }

    if (m_bHasLessColor)
    {
        if (Settings.m_ColorFilter.m_bEnabled == 0)
        {
            Settings.m_ColorFilter = {};
            Settings.m_ColorFilter.m_bEnabled = 1;
        }

        Settings.m_ColorFilter.m_Saturation *= m_ColorFactor;
    }
}

} // namespace snow
