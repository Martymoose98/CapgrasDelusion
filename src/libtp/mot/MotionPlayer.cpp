#include "libtp/mot/MotionPlayer.h"

#include <algorithm>
#include <cmath>

namespace tp::mot
{

static constexpr float kFramesPerSecond = 60.0f;
static constexpr float kShortestFade = 0.0001f; // 0x140841630

/** @brief A frame inside the motion: round the loop, or held at the end. A motion that runs backwards from its start begins at its end. */
static float GetFirstFrame(const MotionOrder& Order, float LastFrame) noexcept
{
    float Frame = std::clamp(Order.m_Frame, 0.0f, std::max(LastFrame, 0.0f));

    if (Order.m_bLoops)
    {
        Frame = LastFrame > 0.0f ? fmodf(Order.m_Frame, LastFrame) : 0.0f;
        Frame = Frame < 0.0f ? Frame + LastFrame : Frame;
    }

    return Order.m_Speed < 0.0f && Frame == 0.0f ? LastFrame : Frame;
}

void MotionPlayer::Start(const Cjf& Skeleton, const Cmf& Motion, const MotionOrder& Order)
{
    m_Motion = Order.m_Motion;
    m_Speed = Order.m_Speed;
    m_bLoops = Order.m_bLoops;
    m_bEnded = false;
    m_pSkeleton = &Skeleton;
    m_Data = Motion;
    m_Frame = GetFirstFrame(Order, static_cast<float>(Motion.GetFrameCount()) - 1.0f);
    m_PreviousFrame = m_Frame;

    m_Tracks.clear();

    for (int32_t Bone = 0; Bone < Skeleton.GetBoneCount(); ++Bone)
    {
        m_Tracks.push_back(Motion.FindTrack(Bone, Skeleton.GetBoneName(Bone)));
    }
}

void MotionPlayer::Fade(float From, float To, float Seconds, float Curve) noexcept
{
    const bool AtOnce = Seconds <= kShortestFade;

    m_FadeCurve = Curve;
    m_FadeFrom = From;
    m_FadeTo = To;
    m_FadeTime = Seconds;
    m_FadePassed = AtOnce ? Seconds : 0.0f;
    m_Weight = AtOnce ? To : From;

    if (m_Weight <= 0.0f && To <= 0.0f)
    {
        Stop();
    }
}

void MotionPlayer::AdvanceFade(float Seconds) noexcept
{
    m_FadePassed += Seconds;

    // The curve is bent the same way at both ends, so the two halves are worked out from their own end.
    const float Half = (m_FadeTo - m_FadeFrom) * 0.5f;
    const float Way = 2.0f * std::min(m_FadeTime, m_FadePassed) / m_FadeTime;

    m_Weight = Way > 1.0f ? m_FadeTo - powf(2.0f - Way, m_FadeCurve) * Half : m_FadeFrom + powf(Way, m_FadeCurve) * Half;
}

void MotionPlayer::SetFrame(float Frame) noexcept
{
    const float LastFrame = static_cast<float>(m_Data.GetFrameCount()) - 1.0f;

    if (m_bLoops)
    {
        m_Frame = LastFrame > 0.0f ? fmodf(Frame, LastFrame) : 0.0f;
        m_Frame = m_Frame < 0.0f ? m_Frame + LastFrame : m_Frame;
    }
    else
    {
        m_Frame = std::clamp(Frame, 0.0f, std::max(LastFrame, 0.0f));
    }

    m_PreviousFrame = m_Frame;
    m_bEnded = false;
}

void MotionPlayer::Advance(float Seconds) noexcept
{
    if (!IsPlaying())
    {
        return;
    }

    const float LastFrame = static_cast<float>(m_Data.GetFrameCount()) - 1.0f;

    m_PreviousFrame = m_Frame;
    m_Frame += m_Speed * Seconds * kFramesPerSecond;
    m_bEnded = false;

    if (m_FadeTo != m_Weight)
    {
        AdvanceFade(Seconds);
    }

    // One that is only just coming in has no weight either while no time passes, and the older engine steps its models without time, too.
    if (m_Weight <= 0.0f && m_FadeTo <= 0.0f)
    {
        Stop();
        return;
    }

    if (m_bLoops && LastFrame > 0.0f)
    {
        m_bEnded = m_Frame < 0.0f || m_Frame >= LastFrame;

        for (; m_Frame < 0.0f; m_Frame += LastFrame)
        {
        }

        for (; m_Frame >= LastFrame; m_Frame -= LastFrame)
        {
        }
    }
    else if ((m_Speed > 0.0f && m_Frame >= LastFrame) || (m_Speed < 0.0f && m_Frame <= 0.0f))
    {
        m_Frame = m_Speed > 0.0f ? LastFrame : 0.0f;
        m_bEnded = true;
    }
}

void MotionPlayer::GetPose(std::span<BonePose> Pose, const BoneMask* Mask) const noexcept
{
    const std::span<const BonePose> Rest = m_pSkeleton->GetRestPose();

    for (size_t Bone = 0; Bone < Rest.size() && Bone < Pose.size(); ++Bone)
    {
        const int32_t Track = m_Tracks[Bone];

        Pose[Bone] = m_bDifference ? BonePose() : Rest[Bone];

        if (Mask != nullptr && (!(*Mask)[Bone] || !m_Data.Moves(Track)))
        {
            continue;
        }

        m_Data.GetRotation(Track, m_Frame, m_Engine, Pose[Bone].m_Rotation);
        m_Data.GetPosition(Track, m_Frame, Pose[Bone].m_Position);

        if (m_bWithScale)
        {
            m_Data.GetScale(Track, m_Frame, Pose[Bone].m_Scale);
        }
    }
}

K_MATH::CMatrix MotionPlayer::GetRootStep(void) const noexcept
{
    if (m_Speed == 0.0f || m_Frame == m_PreviousFrame)
    {
        return K_MATH::CMatrix();
    }

    const K_MATH::CMatrix Now = m_Data.GetRoot(m_Frame, m_Engine);
    const K_MATH::CMatrix BackToBefore = K_MATH::Inverse(m_Data.GetRoot(m_PreviousFrame, m_Engine));

    if (!m_bEnded || !m_bLoops)
    {
        return BackToBefore * Now;
    }

    // Over the end: from the frame before to the end, then from the start to this frame. Backwards the two change places.
    const float LastFrame = static_cast<float>(m_Data.GetFrameCount() - 1);
    const K_MATH::CMatrix End = m_Data.GetRoot(m_Speed < 0.0f ? 0.0f : LastFrame, m_Engine);
    const K_MATH::CMatrix Start = m_Data.GetRoot(m_Speed < 0.0f ? LastFrame : 0.0f, m_Engine);

    return BackToBefore * End * (K_MATH::Inverse(Start) * Now);
}

K_MATH::CMatrix TurnIntoWorld(const K_MATH::CMatrix& Step, const K_MATH::CMatrix& Root) noexcept
{
    K_MATH::CMatrix Turn = Root;
    Turn.SetColumn(K_MATH::kTranslationColumn, {});

    K_MATH::CMatrix Result = Step;
    Result.SetColumn(K_MATH::kTranslationColumn, K_MATH::Transform(Turn, Step.GetColumn(K_MATH::kTranslationColumn)));

    return Result;
}

} // namespace tp::mot
