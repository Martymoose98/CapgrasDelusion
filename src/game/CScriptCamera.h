#pragma once

#include <cstdint>

#include "game/CCamera.h"

/**
 * @brief The camera that a script leads from one place to another, or round a place. Class name from RTTI (vtable 0x140B7CE18). The one
 * that scripts use is at 0x1432C4EE0; it is number 2 of _ChangeCamera.
 */
class CScriptCamera final : public CCamera
{
public:
    /** @brief Where it is, and what is in the middle of its picture. */
    struct View
    {
        tp::K_MATH::CVector m_Eye;
        tp::K_MATH::CVector m_Target;
        float m_Roll = 0.0f; // radians
    };

    static CScriptCamera& GetInstance(void);

    /** @brief _SetScriptCameraStart and _SetScriptCameraEnd, 0x140701670 and 0x1407014D0 (read). It goes on a straight line from then on. */
    void SetStart(const View& From) noexcept;
    void SetEnd(const View& To) noexcept;

    /**
     * @brief _SetScriptCameraCircular, 0x1407011F0 (read): round a place, so far from it.
     * @param Yaw and Pitch are where it begins, YawWay and PitchWay how far it goes. Radians.
     */
    void SetCircle(const tp::K_MATH::CVector& Middle, float Radius, float Yaw, float YawWay, float Pitch, float PitchWay) noexcept;

    /** @brief At once, vertical, radians. _SetScriptCameraStatus, 0x140701810 (read). */
    void SetFieldOfView(float Radians) noexcept { m_FieldOfView = Radians; }

    /** @brief It goes, and takes so long to get up its speed and to slow down. 0x140341C40 (read). */
    void Start(float Seconds, float SpeedsUp = 0.0f, float SlowsDown = 0.0f) noexcept;

    /** @brief 0x14033AAD0 (read). */
    void Calculate(bool IsActive, float Seconds) override;

    /** @brief 13: 0x14033B060 (read): it stands at its start. */
    void OnActivate(void) override;

    tp::K_MATH::CVector GetTarget(void) const noexcept override { return m_Target; }
    float GetDistance(void) const noexcept override { return m_Distance; }

private:
    static constexpr float kNoCircle = -1.0f;

    /** @brief Where it is after a share of the way. */
    View GetView(float Share) const noexcept;
    tp::K_MATH::CVector GetPlaceOnCircle(float Share) const noexcept;

    /** @brief How the time goes on with a slow start and a slow end. */
    void Advance(float Seconds) noexcept;

    View m_Start;                // +0x4E0
    View m_End;                  // +0x510
    float m_Radius = kNoCircle;  // +0x534
    float m_Yaw[2] = {};         // +0x538 and +0x540
    float m_Pitch[2] = {};       // +0x53C and +0x544
    float m_Duration = 0.0f;     // +0x548
    float m_Time = 0.0f;         // +0x54C
    bool m_bGoes = false;        // +0x550
    bool m_bIsThere = false;     // +0x551
    float m_SpeedsUp = 0.0f;     // +0x554
    float m_SlowsDown = 0.0f;    // +0x558
    float m_SpeedingTime = 0.0f; // +0x55C
    float m_SlowingLeft = 0.0f;  // +0x560
    tp::K_MATH::CVector m_Target; // +0x3A0
    float m_Distance = 0.0f;      // +0x3E0
};
