#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "game/CActor.h"
#include "game/LerpParameter.h"
#include "game/PlayerSpec.h"
#include "libtp/math/KMath.h"

namespace snow
{

/**
 * @brief Turns a head to what there is to look at. Class name from RTTI (snow::player_neck_controller, by the type of its list of points);
 * +0x6C5D8 of the player. Not built: whom the player has locked on to or fights, the camera as something to look at, and the slow start
 * after a script has moved the player (+0x1000, 0x1406B7320).
 */
class player_neck_controller
{
public:
    /** @brief What is looked at, in the order of NeckSpec::m_Limits. +0x154. */
    enum class Target : uint8_t
    {
        Forced = 0, // a place that a script gives, or whom the player has locked on to
        Book = 1,
        Speaker = 2,
        Camera = 3,
        Opponent = 4,
        Enemy = 5,
        Point = 6, // one of those that a script has registered
        Person = 7,
        Companion = 8,
        None = 0xFF,
    };

    /** @brief Who may switch it off; it works while nobody does. +0xFE8. */
    enum class Switch : uint8_t
    {
        Script = 0,
        Action = 1,
    };

    /** @brief The row has to stay. 0x1406D0BB0 (read). */
    void SetSpec(const NeckSpec* pSpec) noexcept { m_pSpec = pSpec; }

    /** @brief 0x140565F70 (read). AtOnce: the head is straight again in the next picture. */
    void SetActive(Switch By, bool IsActive, bool AtOnce) noexcept;

    /** @brief How fast the head turns, 1 for as always. +0xFEC. */
    void SetSpeed(float Rate) noexcept { m_Speed = Rate; }

    /** @brief A place that goes before everything else, or no longer. +0xFF2. */
    void SetForcedPoint(const std::optional<tp::K_MATH::CVector>& Place) noexcept { m_ForcedPoint = Place; }

    /** @brief Whom the player talks with goes before everything, or nobody any more. 0x140673BE0 (read), +0x62D60 of the player. */
    void SetPartner(const CActor* pOther) noexcept { m_Partner = pOther != nullptr ? pOther->GetHandle() : CActor::Handle(); }

    /** @brief The book goes before all but a forced point. +0xFF0, the command NeckRotationToWhiteBook. */
    void SetLooksAtBook(bool Value) noexcept { m_bLooksAtBook = Value; }

    /**
     * @brief Something in the map that is worth a look, by a number of the script's, seen from Distance on; 0 for the player's own.
     * 0x1406FE5A0, 0x1406E8DF0 and 0x1406E5C10 (read).
     */
    void AddPoint(int32_t Number, const tp::K_MATH::CVector& Place, float Distance);
    void RemovePoint(int32_t Number) noexcept;
    void ClearPoints(void) noexcept { m_Points.clear(); }

    /** @brief Looks at nothing. AtOnce: without a way. 0x140623E60 and 0x140622A80 (read). */
    void Reset(bool AtOnce) noexcept;

    /**
     * @brief Chooses what to look at. 0x140622B70 (read), at the end of a frame.
     * @param Head its place, with the axes of an actor: left, up, ahead
     */
    void Choose(float Seconds, const CActor& Self, const tp::K_MATH::CMatrix& Head);

    /**
     * @brief One step of the turn. 0x140622280 and 0x140623F60 (read).
     * @param IsMoving walking, running or dashing: then the head turns less far to one side and further to the other
     */
    void Update(float Seconds, const tp::K_MATH::CMatrix& Head, bool IsMoving) noexcept;

    /** @brief The angles now: to the left, and down. */
    float GetYaw(void) const noexcept { return m_Yaw.Get(); }
    float GetPitch(void) const noexcept { return m_Pitch.Get(); }
    Target GetTarget(void) const noexcept { return m_Target; }

    /** @brief Whether the head is not straight ahead. */
    bool IsTurned(void) const noexcept;

private:
    /** @brief unique_point_data in the type information; the names of the fields are ours. */
    struct Point
    {
        int32_t m_Number;
        tp::K_MATH::CVector m_Place;
        float m_Distance;
    };

    bool IsActive(void) const noexcept;
    std::optional<tp::K_MATH::CVector> FindTargetPlace(void) const;
    void Look(Target At, const CActor::Handle& Actor, const tp::K_MATH::CVector& Place, float Distance) noexcept;

    /** @brief Whether something of a kind may be looked at from there. 0x140623540 (read). IsCurrent: what is looked at already may go a
     * little further away. */
    bool CanSee(Target At, const tp::K_MATH::CVector& Place, const tp::K_MATH::CMatrix& Head, float Distance, bool IsCurrent) const;

    /** @brief The nearest of a kind, and then that is looked at. 0x140621E90 (read). */
    bool LookAtActor(Target At, uint32_t Kinds, const CActor& Self, const tp::K_MATH::CMatrix& Head);
    bool LookAtPoint(const tp::K_MATH::CMatrix& Head);

    const NeckSpec* m_pSpec = nullptr;                // +0x00
    lerp_parameter<float> m_Yaw;                      // +0x10
    lerp_parameter<float> m_Pitch;                    // +0xB0
    Target m_Target = Target::None;                   // +0x154
    CActor::Handle m_Actor;                           // +0x158
    tp::K_MATH::CVector m_Place;                      // +0x160
    float m_Distance = 0.0f;                          // +0x170, of a point with one of its own
    std::vector<Point> m_Points;                      // +0x178
    Target m_Next = Target::Enemy;                    // +0xFB0, what is searched for next
    float m_SearchTime = 0.0f;                        // +0xFE0, until then nothing is
    std::array<bool, 2> m_bIsActive = { true, true }; // +0xFE8
    float m_Speed = 1.0f;                             // +0xFEC
    bool m_bLooksAtBook = false;                      // +0xFF0
    std::optional<tp::K_MATH::CVector> m_ForcedPoint; // +0xFF2
    CActor::Handle m_Partner;                         // ours is here, not in the player
    lerp_parameter<float> m_YawRate;                  // +0x10A0: the rate itself grows slowly
};

} // namespace snow
