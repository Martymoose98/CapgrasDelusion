#include "libtp/mot/BonePose.h"

#include <algorithm>

namespace tp::mot
{

K_MATH::CMatrix MakeMatrix(const BonePose& Pose, bool WithScale) noexcept
{
    return WithScale ? K_MATH::MakeTransform(Pose.m_Position, Pose.m_Rotation, Pose.m_Scale)
                     : K_MATH::MakeTransform(Pose.m_Position, Pose.m_Rotation, 1.0f);
}

void Blend(std::span<BonePose> Pose, std::span<const BonePose> Other, float Passed, bool WithScale) noexcept
{
    const size_t Count = std::min(Pose.size(), Other.size());

    for (size_t Bone = 0; Bone < Count; ++Bone)
    {
        K_MATH::CQuaternion Target = Other[Bone].m_Rotation;

        // Slerp would turn the first one round instead. That is the same rotation, but for half a turn the sign says which way the next
        // step goes.
        if (K_MATH::Dot(Pose[Bone].m_Rotation, Target) < 0.0f)
        {
            Target = { -Target.m_X, -Target.m_Y, -Target.m_Z, -Target.m_W };
        }

        Pose[Bone].m_Rotation = K_MATH::Slerp(Pose[Bone].m_Rotation, Target, Passed);
        Pose[Bone].m_Position = K_MATH::Lerp(Pose[Bone].m_Position, Other[Bone].m_Position, Passed);

        if (WithScale)
        {
            Pose[Bone].m_Scale = K_MATH::Lerp(Pose[Bone].m_Scale, Other[Bone].m_Scale, Passed);
        }
    }
}

void Mix(BonePose& Pose, const BonePose& Other, float Passed, bool WithScale) noexcept
{
    Pose.m_Rotation = K_MATH::Nlerp(Pose.m_Rotation, Other.m_Rotation, Passed);
    Pose.m_Position = K_MATH::Lerp(Pose.m_Position, Other.m_Position, Passed);

    if (WithScale)
    {
        Pose.m_Scale = K_MATH::Lerp(Pose.m_Scale, Other.m_Scale, Passed);
    }
}

void Add(BonePose& Pose, const BonePose& Difference, float Share, bool WithScale) noexcept
{
    BonePose Part = Difference;

    if (Share != 1.0f)
    {
        Part.m_Rotation = K_MATH::Nlerp(K_MATH::CQuaternion(), Difference.m_Rotation, Share);
        Part.m_Position = Difference.m_Position * Share;
        Part.m_Scale = K_MATH::Lerp({ 1.0f, 1.0f, 1.0f }, Difference.m_Scale, Share);
    }

    if (!WithScale)
    {
        Pose.m_Position = K_MATH::Rotate(Part.m_Rotation, Pose.m_Position) + Part.m_Position;
        Pose.m_Rotation = Part.m_Rotation * Pose.m_Rotation;

        return;
    }

    // With sizes the product may lean, so retail goes through matrices and takes the parts out again.
    const K_MATH::CMatrix Sum = MakeMatrix(Part, true) * MakeMatrix(Pose, true);

    Pose.m_Rotation = K_MATH::GetRotation(K_MATH::RemoveScale(Sum));
    Pose.m_Position = Sum.GetColumn(K_MATH::kTranslationColumn);
    Pose.m_Scale = K_MATH::GetScale(Sum);
}

} // namespace tp::mot
