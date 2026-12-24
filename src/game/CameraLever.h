#pragma once

#include "game/LerpParameter.h"
#include "game/PlayerInput.h"
#include "libtp/math/KMath.h"

/**
 * @brief The player looks round a little with a camera that otherwise stands or goes by itself: it turns as far as the stick is out, and
 * comes back when that is let go. A script says so for each camera. No type information, a part of every camera from +0x120 on; the name is
 * after the scripts' word for it. 0x140339B30 (read), but for a way without the settings of 0x14116D118, which are always there.
 */
class CameraLever
{
public:
    /** @brief How far it goes, radians. In game_camera_param.bxon. */
    struct Range
    {
        float m_Yaw = 0.78539819f; // +0x12C and +0x124, without the file
        float m_Pitch = 0.52359879f;
    };

    /** @brief _SetCameraLeverMode: 0x140340FD0 and 0x1403410A0 (read). */
    void SetOn(bool Value) noexcept { m_bIsOn = Value; }

    /** @brief Shares of the range, up to 4. _SetCameraLeverTurnRangeRate and _ClearCameraLeverTurnParams, 0x1406F75E0 and 0x1406E5B70 (read). */
    void SetRates(float Yaw, float Pitch) noexcept;

    /** @brief Straight on at once, for a camera that is not seen. In 0x140339830 (read). */
    void Reset(void) noexcept;

    /** @brief As at the start of a map: nobody turns it. */
    void Clear(void) noexcept;

    /** @param Hands each from -1 to 1, to the right and up */
    void Update(const StickInput& Hands, float Seconds) noexcept;

    /** @brief The camera, turned where it is: about the vertical, and then up or down. */
    tp::K_MATH::CMatrix Turn(const tp::K_MATH::CMatrix& Camera, const Range& Most) const noexcept;

    /** @brief What the hands ask for: the stick, or else the mouse. 0x1403D36F0 and 0x1403D3840 (read). */
    static StickInput GetHands(const PlayerInput& Input, float Seconds) noexcept;

private:
    static constexpr float kRate = 0.06f; // 0x14116D124, of what is left in a sixtieth of a second
    static constexpr float kLeast = 0.001f;

    bool m_bIsOn = false;                                       // +0x120
    float m_YawRate = 1.0f;                                     // +0x374
    float m_PitchRate = 1.0f;                                   // +0x370
    lerp_parameter<float> m_Yaw{ 0.0f, kRate, kLeast, kLeast }; // +0x190, a share of the range
    lerp_parameter<float> m_Pitch{ 0.0f, kRate, kLeast, kLeast }; // +0x230
};
