#pragma once

#include <cstdint>

#include "game/CActor.h"
#include "libtp/math/KMath.h"
#include "libtp/mot/Damping.h"

class CActorModelBase;

/**
 * @brief How the head of somebody in a map turns to a place: people, animals and enemies have one, at +0x15720 (set up by 0x14015FD90 and
 * 0x1401EE540, read). The type information does not name it, so the name is ours. The player has another one
 * (snow::player_neck_controller).
 *
 * The angles are measured from the head as it is, so already turned, and are the goals of the turn itself. Therefore a head comes to rest
 * half-way: the angle that is left is then as large as the one that it has turned. That is what retail's steps do (read: the parts of a
 * model, 0x140151F80, are placed after the turn, slot 255), and ours has to do the same.
 *
 * Whoever has one calls Choose() while the frame is worked out and Turn() on the pose. Whom they notice by themselves they know better
 * (CActorHumanNpc::LookAround). Not built here: that they nod (0x1401989D0, +0x15860), and state 5, in which the rate is 0.15 and the
 * angles are measured from the body (0x1401F0D60 and 0x1401EE290).
 */
class HeadLook
{
public:
    /** @brief Within a frame the more important goes first; of two alike the later one. */
    enum class Priority : int32_t
    {
        None = -1,
        Seen = 2,
        Script = 8,
    };

    static constexpr float kRate = 0.1f; // of the way in a sixtieth of a second

    /** @brief How far a head turns, and how far to the side something may be to be looked at, in radians. */
    struct Limits
    {
        float m_Yaw;
        float m_Pitch;
        float m_YawReach;        // +0x100
        float m_PitchReach;      // +0x104
        bool m_bNarrows = false; // turned to the side it goes less far up and down
    };

    /** @brief With the limits of people. */
    HeadLook(void) noexcept;

    void SetLimits(const Limits& New) noexcept;
    const Limits& GetLimits(void) const noexcept { return m_Limits; }

    // Whom.

    /** @brief A talk or a script says where the head turns: then it goes to the side as far as it can. +0x15864, 0x14019C8C0 (read). */
    void SetLed(bool Value) noexcept { m_bIsLed = Value; }
    bool IsLed(void) const noexcept { return m_bIsLed; }

    /** @brief Whom they look at from now on, or nobody. Nothing happens unless the head is led. 0x14019C900 (read). */
    void SetTarget(const CActor* pOther) noexcept;

    /**
     * @brief At the end of a talk: whom they look at becomes the last one, at whom they look for so long, and then until they do not see
     * them. The head must no longer be led when Choose() comes next, or that one is forgotten. 0x14019C720 (read).
     */
    void KeepLooking(float Seconds) noexcept;

    /** @brief The last one, or null: about whom Choose() wants to know whether they are seen. */
    const CActor* GetLast(void) const noexcept { return CActor::Find(m_Last); }

    /** @brief Whom they look at, or null, but for the last one. */
    const CActor* GetTarget(void) const noexcept { return CActor::Find(m_Target); }

    /** @brief Whom they have noticed by themselves, or nobody. For a head that is not led; a part of 0x1401989D0 (read). */
    void SetNoticed(const CActor* pOther) noexcept { m_Target = pOther != nullptr ? pOther->GetHandle() : CActor::Handle(); }

    /** @brief A place that a script gives, for while they look at nobody. 0x140703540 (read). @param Rate see SetRate() */
    void LookAtPoint(const tp::K_MATH::CVector& Place, float Rate) noexcept;

    /** @brief 0x1406E8EE0 (read). */
    void StopLookingAtPoint(void) noexcept;

    // The two calls.

    /**
     * @brief 0x14019B390, 0x1401989D0 and 0x14019C7A0 (read).
     * @param Head its place, with the axes of an actor: left, up, ahead
     * @param SeesLast whether they see GetLast()
     */
    void Choose(float Seconds, const tp::K_MATH::CMatrix& Head, bool SeesLast = false) noexcept;

    /** @brief 0x140198920 (read), from CActorModelBase::AdjustPose(). */
    void Turn(float Seconds, CActorModelBase& Self) noexcept;

    // And how.

    /** @brief 0x140160760 and, with kRate, 0x140160070 (read). */
    void SetRate(float Rate) noexcept { m_Yaw.m_Rate = m_Pitch.m_Rate = Rate; }

    /** @brief How it turns to the side, for programs: radians in a frame of 1/60 s at least and at most, and the share of the way. */
    void SetYawSteps(float Least, float Most, float Rate) noexcept
    {
        m_Yaw.m_MinStep = Least;
        m_Yaw.m_MaxStep = Most;
        m_Yaw.m_Rate = Rate;
    }

    /** @brief At the start of a frame: nothing to look at, so the head goes back. 0x140160050 (read). */
    void Reset(bool AtOnce) noexcept;

    /**
     * @brief Turns to a place from now on, for this frame. 0x1401EC5E0 and 0x140160080 (read).
     * @param Head its place, with the axes of an actor: left, up, ahead
     * @param Always also if the place is too far to the side
     * @return false if it is too far to the side
     */
    bool LookAt(const tp::K_MATH::CVector& Place, Priority Rank, const tp::K_MATH::CMatrix& Head, bool Always) noexcept;

    /**
     * @brief Whether a place is not too far to the side. Further away than Distance it has to be more and more straight ahead, and beyond
     * twelve metres nothing is within reach. 0x14015FDD0 (read).
     */
    bool IsWithinReach(const tp::K_MATH::CVector& Place, const tp::K_MATH::CMatrix& Head, float Distance) const noexcept;

    /** @brief One step of the turn. 0x14015F550 (read). */
    void Update(float Seconds) noexcept;

    /** @brief The angles now: to the left, and down. */
    float GetYaw(void) const noexcept { return m_Yaw.m_Value; }
    float GetPitch(void) const noexcept { return m_Pitch.m_Value; }
    Priority GetPriority(void) const noexcept { return m_Priority; }

private:
    void Narrow(float Yaw) noexcept;

    Limits m_Limits;

    Priority m_Priority = Priority::None;   // +0x00
    tp::mot::CDampNo<float> m_Yaw;          // +0x20
    tp::mot::CDampNo<float> m_Pitch;        // +0x48
    tp::mot::CAtanNoSec<float> m_YawLimit;  // +0x70
    tp::mot::CAtanNoSec<float> m_UpLimit;   // +0xA0
    tp::mot::CAtanNoSec<float> m_DownLimit; // +0xD0

    CActor::Handle m_Target;     // +0x15830 of the person
    CActor::Handle m_Last;       // +0x15838
    float m_LastSeconds = 0.0f;  // +0x15840
    tp::K_MATH::CVector m_Point; // +0x15850
    bool m_bIsLed = false;       // +0x15864
    bool m_bHasPoint = false;    // +0x15865
};
