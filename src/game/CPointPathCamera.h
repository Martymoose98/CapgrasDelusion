#pragma once

#include "game/CCamera.h"
#include "game/PathFile.h"

/**
 * @brief The camera that goes a way out of a file with ways. Class name from RTTI (vtable 0x140B7D4E0); the object is at 0x1432E7430. Not
 * built: its own shake.
 */
class CPointPathCamera final : public CCamera
{
public:
    static CPointPathCamera& GetInstance(void);

    /** @brief The way has to stay until the camera is let go of. 0x14033E060 and 0x140341C20 (read). */
    void Start(const PathFile::Way& Way, float Speed, bool Loops);

    /** @brief It looks at whoever is on another way, or a little beside them; null for nobody. +0x508 and +0x520. */
    void LookAt(const PathPlayer* pTarget, const tp::K_MATH::CVector& Offset) noexcept;

    /** @brief What the whole way is moved by. +0x530. */
    void SetPlace(const tp::K_MATH::CMatrix& Place) noexcept { m_Place = Place; }

    /** @brief How fast it goes from now on. 0x140341090 (read). */
    void SetWaySpeed(float Speed) noexcept { m_Way.SetSpeed(Speed); }
    const PathPlayer& GetWay(void) const noexcept { return m_Way; }

    /** @brief At the end of its way, and whoever it looks at at the end of theirs. 0x1403401B0 (read). */
    bool IsOver(void) const noexcept { return m_Way.IsOver() && (m_pTarget == nullptr || m_pTarget->IsOver()); }
    void Stop(void) noexcept;

    /** @brief How far from it the point is by which the picture goes to another camera and back. +0x3E0. */
    void SetDistance(float Metres) noexcept { m_Distance = Metres; }
    float GetDistance(void) const noexcept override { return m_Distance; }
    tp::K_MATH::CVector GetTarget(void) const noexcept override;

    /** @brief 0x14033C530 (read): it stands where the way was before this step. */
    void Calculate(bool IsActive, float Seconds) override;

private:
    PathPlayer m_Way;                      // +0x500
    const PathPlayer* m_pTarget = nullptr; // +0x508
    tp::K_MATH::CVector m_TargetOffset;    // +0x520
    tp::K_MATH::CMatrix m_Place;           // +0x530
    float m_Distance = 1.0f;
};
