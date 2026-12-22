#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "libtp/mot/BonePose.h"

namespace tp::mot
{

/**
 * @brief Goes over to a new motion without playing the old one any longer: what sets the two apart, and how fast it was changing, dies away
 * on a curve of the fifth degree. Known from talks as inertialization. An object of its own beside a channel (its +0x70), which not every
 * channel has; retail has no name for it.
 */
class PoseInertia
{
public:
    /** @brief The next pose is the first of a new motion. 0x1408DFAB0 (read). */
    void Begin(float Seconds) noexcept;

    /** @brief A step of time begins. 0x1408DFAD0 (read). */
    void Advance(float Seconds) noexcept;

    /** @brief Puts what is left of the difference on a pose, and remembers the result once a step. 0x1408DEFA0 (read). */
    void Apply(std::span<BonePose> Pose);

private:
    /** @brief A number that goes to 0 and stands still there. */
    struct Curve
    {
        /** @brief From a value and its speed. 0x1408DF930 (read). */
        void Set(float Value, float Speed, float Seconds) noexcept;

        /** @brief Inlined in 0x1408DEFA0 and 0x1408DF200 (read). */
        float Get(float Seconds) const noexcept;

        float m_Value = 0.0f;
        float m_Speed = 0.0f;
        float m_Seconds = 0.0f; // shorter than asked for if the value would shoot past 0
        float m_Acceleration = 0.0f;
        float m_Fifth = 0.0f;
        float m_Fourth = 0.0f;
        float m_Third = 0.0f;
    };

    struct Bone
    {
        Curve m_Angle;
        K_MATH::CVector m_Axis;
        Curve m_Distance;
        K_MATH::CVector m_Direction;
        BonePose m_Last;
        BonePose m_BeforeLast;
    };

    /** @brief 0x1408DFAE0 (read). */
    void SetCurves(std::span<const BonePose> Pose) noexcept;

    /** @brief 0x1408DF390 (read). */
    static void SetTurn(Bone& Target, const K_MATH::CQuaternion& New, float Step, float Seconds) noexcept;

    float m_Seconds = 0.0f;      // +0x0C
    float m_Passed = 0.0f;       // +0x10
    bool m_bActive = false;      // +0x14
    bool m_bRemembered = false;  // +0x15: this step's pose
    float m_Step = 0.0f;         // +0x18
    float m_PreviousStep = 0.0f; // +0x1C
    uint32_t m_PoseCount = 0;    // +0x20: remembered so far
    std::vector<Bone> m_Bones;   // +0x28, 176 bytes each
};

} // namespace tp::mot
