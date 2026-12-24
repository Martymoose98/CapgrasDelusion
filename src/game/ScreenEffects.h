#pragma once

#include "libtp/gx/PfxSettings.h"
#include "libtp/math/KMath.h"

namespace snow
{

/**
 * @brief The blurs of the whole picture, for which the game's code asks: actions, scripts, scenes of the story. The object is at 0x14372A0D0
 * and has no type information, so the name is ours. Not built: the glitch, for which nothing asks that is built, and the blur that starts
 * from pixels of the screen (0x1403598E0), which is for giants and small scenes along a path.
 */
class ScreenEffects
{
public:
    static ScreenEffects& GetInstance(void);

    /** @brief How a blur that runs away from a place, or along a direction, looks at its start. */
    struct Blur
    {
        float m_Length = 0.0f;
        float m_Strength = 0.0f; // how much of it is mixed in; falls to nothing in the time that it has
        float m_DistancePower = 1.0f;
    };

    /**
     * @brief The last pictures shine through: for so many seconds as strong as it is, then it loses the part Decay with every sixtieth of a
     * second. Not while a cross-fade is on. 0x14035BB30 (read).
     */
    void SetCameraBlur(float Seconds, float Strength, float Decay) noexcept;

    /** @brief Of the one that is there, for a scene whose curve says it anew in every frame. */
    void SetCameraBlurStrength(float Strength) noexcept;

    /** @brief From the picture as it is to the next ones. 0x14035BB70 (read). */
    void SetCrossFade(float Seconds, float Strength = 1.0f) noexcept;

    /** @brief Away from a place in the world. 0x14035C420, 0x14035C3D0 and 0x14035C570 (read), of which the last takes the length as it is. */
    void SetRadialBlur(const tp::K_MATH::CVector& Place, const Blur& Look, float Seconds) noexcept;

    /** @brief Away from a place on the screen, 0 to 1. 0x14035C480 (read). */
    void SetRadialBlurOnScreen(float X, float Y, const Blur& Look, float Seconds) noexcept;

    /** @brief The same way everywhere. 0x14035C000 (read). @param Angle in radians, from below to the right */
    void SetDirectionBlur(float Angle, const Blur& Look, float Seconds) noexcept;

    /** @brief One that stays as it is until the next one. 0x14035C4F0 (read). */
    void SetSteadyBlur(float X, float Y, const Blur& Look, bool IsDirection) noexcept;

    /** @brief The part by which the lengths in actions, scripts and scenes are larger than those of the shader. In 0x14035C420 and others. */
    static constexpr float kLengthScale = 0.2f;

    /** @brief A number that rises, stays and falls, all in seconds. */
    struct Swell
    {
        float m_Value = 0.0f;
        float m_Rise = 0.0f;
        float m_Stay = 0.0f;
        float m_Fall = 0.0f;

        float GetLength(void) const noexcept { return m_Rise + m_Stay + m_Fall; }
        float Get(float Time) const noexcept;
    };

    /** @brief A soft picture over the sharp one. 0x14035BF80 (read). */
    void SetDiffusion(const Swell& BlendFactor, const Swell& Variance) noexcept;

    /** @brief While it is on the stage's saturation is multiplied with this. 0x14035C370 (read). */
    void SetLessColor(bool IsOn, float Factor = 1.0f) noexcept;

    /** @brief 0x14035B880 (read): all of it ends. */
    void Reset(void) noexcept { *this = ScreenEffects(); }

    /** @brief 0x14035B290 (read). */
    void Update(float Seconds) noexcept;

    /**
     * @brief Hands it over, on top of what the stage says. A part of 0x14035A120 (read). The camera is that of the picture before: retail has
     * this one's, and nobody sees the difference.
     */
    void Fill(tp::gx::PfxSettings& Settings) const noexcept;

private:
    ScreenEffects(void) = default;

    void SetBlur(const tp::K_MATH::CVector& Place, const Blur& Look, float Seconds) noexcept;

    // The camera's blur, +0x02 to +0x1C.
    bool m_bHasCameraBlur = false;
    float m_CameraStrength = 0.0f;
    float m_CameraRate = 1.0f; // what is left after a sixtieth of a second
    float m_CameraSeconds = 0.0f;
    float m_CameraTime = 0.0f;

    // The one that runs away from somewhere, +0x20 to +0x6C.
    bool m_bHasBlur = false;
    bool m_bIsInWorld = false;
    bool m_bIsDirection = false;
    tp::K_MATH::CVector m_Place; // in the world or on the screen
    Blur m_Blur;
    float m_BlurSeconds = 0.0f; // 0: for good
    float m_BlurTime = 0.0f;

    // The cross-fade, +0x70 to +0x84.
    bool m_bCrossFades = false;
    float m_FadeStrength = 0.0f;
    float m_FadeSeconds = 0.0f;
    float m_FadeTime = 0.0f;

    // The soft picture, +0x480 to +0x4B0.
    bool m_bIsSoft = false;
    Swell m_SoftBlend;
    Swell m_SoftVariance;
    float m_SoftTime = 0.0f;

    // +0x4B1 and +0x4B4
    bool m_bHasLessColor = false;
    float m_ColorFactor = 1.0f;
};

} // namespace snow
