#pragma once

#include <functional>

#include "game/CCamera.h"
#include "libtp/effect_lib/EmtPlayer.h"

/**
 * @brief The camera that follows an animation: those of the scenes, and of the scripts that act a scene out. Class name from RTTI (vtable
 * 0x140B7D330); the object is at 0x1432C5BF0. Not built: the three scenes that move it by hand (0x14033D620), and its own shake.
 */
class CPathCamera final : public CCamera
{
public:
    static CPathCamera& GetInstance(void);

    /** @brief The camera to follow, until the next one. False for one that is not there. 0x140340E70 (read). */
    bool SetPath(const tp::effect_lib::CEmtCameraPlayer& Path) noexcept;

    /** @brief What the whole path is moved by. +0x20580. */
    void SetPlace(const tp::K_MATH::CMatrix& Place) noexcept { m_Place = Place; }

    /**
     * @brief Begins somewhere on it; MoveTo then says where it is. 0x140340AA0 (read).
     * @param End where it is over, or below 0 for its last sample
     */
    void Start(float Seconds, float End) noexcept;

    /** @brief The same, but it goes on by itself and nobody moves it: 0x140340AA0 with a speed. @param OnEnd is called once at its end */
    void StartAlone(float Speed, std::function<void(void)> OnEnd);

    /** @brief It stays where it is. 0x140341CA0 (read). */
    void Stop(void) noexcept { m_bIsPlaying = false; }

    /** @brief _SetEmtPathCameraPlaySpeed: 0x1406F8D40 (read). A new scene sets it back to 1. */
    void SetSpeed(float Speed) noexcept { m_Speed = Speed; }

    /** @brief A time on the path, in seconds. At the end nothing moves it any more. 0x140341810 (read). */
    void MoveTo(float Seconds) noexcept;

    /** @brief Whether the end was reached. +0x574. */
    bool HasEnded(void) const noexcept { return m_bHasEnded; }

    /** @brief 0x14033C410 (read): whoever plays the path moves it, unless it goes alone. */
    void Calculate(bool IsActive, float Seconds) override;

private:
    tp::effect_lib::CEmtCameraPlayer m_Path; // +0x528
    float m_PathEnd = 0.0f;                  // +0x568
    float m_End = 0.0f;                      // +0x56C
    float m_Seconds = 0.0f;                  // +0x570
    bool m_bHasEnded = false;                // +0x574
    bool m_bIsPlaying = false;               // +0x575
    bool m_bGoesAlone = false;               // +0x205C0
    float m_Speed = 1.0f;                    // +0x20578
    std::function<void(void)> m_OnEnd;       // in retail the scripts' own, 0x14041CD60
    tp::K_MATH::CMatrix m_Place;
};
