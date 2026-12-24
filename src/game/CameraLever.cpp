#include "game/CameraLever.h"

#include <algorithm>
#include <cmath>

using namespace tp::K_MATH;

void CameraLever::SetRates(float Yaw, float Pitch) noexcept
{
    static constexpr float kMost = 4.0f; // 0x140D4F0A8

    m_YawRate = std::clamp(Yaw, 0.0f, kMost);
    m_PitchRate = std::clamp(Pitch, 0.0f, kMost);
}

void CameraLever::Reset(void) noexcept
{
    m_Yaw.Set(0.0f);
    m_Pitch.Set(0.0f);
}

void CameraLever::Clear(void) noexcept { *this = CameraLever(); }

void CameraLever::Update(const StickInput& Hands, float Seconds) noexcept
{
    static constexpr float kDeadZone = 0.14f; // 0x140D4F04C

    // To the left and down are above 0 for the angles.
    const bool Turns = m_bIsOn && std::hypot(Hands.m_X, Hands.m_Y) > kDeadZone;
    m_Yaw.SetTarget(Turns ? -Hands.m_X : 0.0f);
    m_Pitch.SetTarget(Turns ? -Hands.m_Y : 0.0f);
    m_Yaw.Update(Seconds);
    m_Pitch.Update(Seconds);
}

CMatrix CameraLever::Turn(const CMatrix& Camera, const Range& Most) const noexcept
{
    const float Yaw = Most.m_Yaw * m_YawRate * m_Yaw.Get();
    const float Pitch = Most.m_Pitch * m_PitchRate * m_Pitch.Get();

    if (Yaw == 0.0f && Pitch == 0.0f)
    {
        return Camera;
    }

    CMatrix Turned = MakeRotationY(Yaw) * Camera * MakeRotationX(Pitch);
    Turned.SetColumn(kTranslationColumn, Camera.GetColumn(kTranslationColumn));

    return Turned;
}

StickInput CameraLever::GetHands(const PlayerInput& Input, float Seconds) noexcept
{
    static constexpr float kFramesPerSecond = 60.0f;
    static constexpr float kMostPixels = 30.0f; // in a sixtieth of a second, for all the way

    if ((Input.m_LookMouse.m_X == 0.0f && Input.m_LookMouse.m_Y == 0.0f) || Seconds <= 0.0f)
    {
        return Input.m_Look;
    }

    const float Pixels = kMostPixels * kFramesPerSecond * Seconds;

    return { std::clamp(Input.m_LookMouse.m_X / Pixels, -1.0f, 1.0f), std::clamp(-Input.m_LookMouse.m_Y / Pixels, -1.0f, 1.0f) };
}
