#pragma once

#include <cstdint>

#include "libtp/math/KMath.h"
#include "libtp/math/XorShift128.h"
#include "libtp/mot/CPhysicalBoneCollision.h"
#include "libtp/mot/Damping.h"
#include "libtp/mot/Pbs.h"

namespace tp::mot
{

class CMotionManagerBase;

/**
 * @brief One bone that swings: a point on a string of a fixed length, hung up where its joint is. The joint is then turned to it. The name
 * is ours, retail has none in its type information (528 bytes, constructor 0x1408495D0). docs/formats/swinging_bones.md has the steps.
 */
class PhysicsBone
{
public:
    /** @brief 0x140847FF0, and what 0x140843B10 takes out of the record (read). */
    PhysicsBone(const PbsBone& Record, int32_t Joint, float Length) noexcept;

    /** @brief Hangs still where the pose has it. 0x14084ACC0 (read). */
    void Reset(const CMotionManagerBase& Manager) noexcept;

    /** @brief The same along the direction in which it hung last; the wind is gone, too. 0x14084B080 (read). */
    void ResetToRest(const CMotionManagerBase& Manager) noexcept;

    /**
     * @brief One step, and the joint's new matrix into the manager's pose. Collision may be null. IsMoved: the model was put somewhere
     * else, and the bone goes along as it is. 0x14084A120 (read).
     */
    void Update(float Seconds, CMotionManagerBase& Manager, const CPhysicalBoneCollision* Collision, bool IsMoved);

    /** @brief Wind at the start and at the end of a chain, blowing a little unevenly; the next steps feel it. 0x14084B170 (read). */
    void AddWind(const K_MATH::CVector& AtStart, const K_MATH::CVector& AtEnd, math::XorShift128& Random, float Unevenness) noexcept;

    /** @brief State of the same bone of another model. No Reset has an effect on it in the next two steps. 0x1408481D0 (read). */
    void CopyState(const PhysicsBone& Other) noexcept;

    /** @brief How much of the motion shows: 0 the swinging alone, 1 the motion alone. +0x1C0. */
    CLinearNoSec<float>& GetMotionShare(void) noexcept { return m_MotionShare; }
    const CLinearNoSec<float>& GetMotionShare(void) const noexcept { return m_MotionShare; }

    /** @brief 0x1408440F0 (read). */
    void SetWindResponse(float Response) noexcept { m_WindResponse = Response; }

    /** @brief Its place in the chain and the length of that; 0x140848070 with 0x14084B480 (read). */
    void SetPlaceInChain(int32_t Place, int32_t Length) noexcept
    {
        m_PlaceInChain = Place;
        m_ChainLength = Length;
    }

    /** @brief Whether the floor under the model holds it. +0xC4. */
    void SetHasFloor(bool Value) noexcept { m_bHasFloor = Value; }

    /** @brief What does not come out of a record: its place in the chain, the wind and the floor. */
    void TakePlaceOf(const PhysicsBone& Other) noexcept;

    int32_t GetJoint(void) const noexcept { return m_Joint; }
    int32_t GetAxisNumber(void) const noexcept { return m_Axis; }
    int32_t GetHoldCount(void) const noexcept { return m_HoldCount; }

    /** @brief Where its end is. +0x30. */
    const K_MATH::CVector& GetTip(void) const noexcept { return m_ShownTip; }
    const K_MATH::CVector& GetOrigin(void) const noexcept { return m_Origin; }
    const K_MATH::CVector& GetVelocity(void) const noexcept { return m_Velocity; }

private:
    struct Step;

    void Integrate(float Seconds, const CPhysicalBoneCollision* Collision) noexcept;
    bool Collide(const CPhysicalBoneCollision* Collision, Step& Current) noexcept;
    void Place(const K_MATH::CVector& Direction, const Step& Current) noexcept;
    void ApplyLimits(const K_MATH::CVector& Direction, const Step& Current) noexcept;
    void UpdateStretch(float Seconds) noexcept;
    bool HasLimits(void) const noexcept;
    float GetScaledLength(void) const noexcept { return m_Scale * m_Length; }

    void FollowOrigin(const K_MATH::CVector& Origin, float Seconds, bool IsMoved) noexcept;
    void ApplyToPose(CMotionManagerBase& Manager, float MotionShare) const;
    void StretchPose(CMotionManagerBase& Manager, float MotionShare) const;

    // The point.
    K_MATH::CVector m_Origin;                                // +0x10
    K_MATH::CVector m_Tip;                                   // +0x20, at the bone's own length
    K_MATH::CVector m_ShownTip;                              // +0x30, with the stretch
    K_MATH::CVector m_RestDirection = { 0.0f, -1.0f, 0.0f }; // +0x40
    K_MATH::CVector m_Direction = { 1.0f, 0.0f, 0.0f };      // +0x50
    K_MATH::CVector m_Velocity;                              // +0x60
    K_MATH::CVector m_ContactNormal;                         // +0x70

    // The stretch, which no shipped bone has.
    bool m_bStretches;           // +0x80
    float m_StretchedLength;     // +0x84
    float m_Length;              // +0x88
    float m_MinLength;           // +0x8C
    float m_MaxLength;           // +0x90
    float m_StretchSpring;       // +0x94
    float m_StretchDamping;      // +0x98
    float m_StretchSpeed = 0.0f; // +0x9C

    // What it is like.
    float m_Stiffness;                         // +0xA0
    float m_Damping;                           // +0xA4
    float m_Limits[2][2];                      // +0xA8
    bool m_bHalfSphere;                        // +0xB8
    float m_Bounce;                            // +0xBC
    float m_ContactTime = 0.0f;                // +0xC0, 1 after a contact, then less by 0.1 a step
    bool m_bHasFloor = true;                   // +0xC4
    float m_FloorHeight = 0.0f;                // +0xCC, the floor is as high as the model stands
    K_MATH::CMatrix m_JointMatrix;             // +0xD0, without its size
    float m_Scale = 1.0f;                      // +0x134, the size of the joint along the bone
    float m_MaxFollow;                         // +0x138
    float m_WindResponse = 1.0f;               // +0x13C
    CDampNo<K_MATH::CVector> m_Force{ 0.01f }; // +0x140
    int32_t m_HoldCount = 0;                   // +0x198

    // How it hangs on the skeleton.
    int32_t m_Joint;                    // +0x1B0
    int32_t m_Axis;                     // +0x1B4
    bool m_bHangsAlongAxis;             // +0x1B8
    float m_LeastMotionShare;           // +0x1BC
    CLinearNoSec<float> m_MotionShare;  // +0x1C0
    PbsBone::StretchMode m_StretchMode; // +0x1E8
    float m_StretchPower;               // +0x1EC
    int32_t m_PlaceInChain = 0;         // +0x1F0
    int32_t m_ChainLength = 1;          // +0x1F4
};

} // namespace tp::mot
