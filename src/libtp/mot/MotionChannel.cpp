#include "libtp/mot/MotionChannel.h"

#include <algorithm>

namespace tp::mot
{

MotionChannel::MotionChannel(int32_t PlayerCount, Mode ChannelMode, Engine ChannelEngine)
    : m_Players(static_cast<size_t>(PlayerCount), MotionPlayer(ChannelEngine)),
      m_Mode(ChannelMode), m_Engine(ChannelEngine)
{
    m_Mask.set();
    SetMode(ChannelMode);
}

void MotionChannel::Reset(void) noexcept
{
    m_pSkeleton = nullptr;
    m_Current = -1;
    m_Weight = m_WeightFrom = m_WeightTo = 1.0f;
    m_WeightTime = m_WeightPassed = 0.0f;
    m_KeptPassed = m_KeptTime = 0.0f;
    m_KeptPose.clear();
    m_Mask.set();
    m_bEnabled = true;
    m_FadeCurve = 1.0f;

    // DELIBERATE DIFFERENCE: 0x140846630 leaves the motions playing in their slots, with the bytes of a file that may be gone; the older
    // manager's 0x140401C00 stops them.
    Stop();
}

void MotionChannel::Stop(void) noexcept
{
    m_Current = -1;

    for (MotionPlayer& Player : m_Players)
    {
        Player.Stop();
    }
}

bool MotionChannel::StopFrom(int32_t FirstMotion) noexcept
{
    const MotionPlayer* const pCurrent = GetCurrent();
    const bool IsCurrent = pCurrent != nullptr && pCurrent->GetMotion() >= FirstMotion;

    for (MotionPlayer& Player : m_Players)
    {
        if (Player.GetMotion() >= FirstMotion)
        {
            Player.Stop();
        }
    }

    m_Current = IsCurrent ? -1 : m_Current;

    return IsCurrent;
}

void MotionChannel::SetMode(Mode ChannelMode) noexcept
{
    m_Mode = ChannelMode;

    for (MotionPlayer& Player : m_Players)
    {
        Player.SetDifference(ChannelMode == Mode::Difference);
    }
}

void MotionChannel::SetWithScale(bool WithScale) noexcept
{
    m_bWithScale = WithScale;

    for (MotionPlayer& Player : m_Players)
    {
        Player.SetWithScale(WithScale);
    }
}

void MotionChannel::SetWeight(float Weight, float Seconds) noexcept
{
    const bool AtOnce = Seconds <= 0.0f;

    m_WeightFrom = m_Weight;
    m_WeightTo = Weight;
    m_WeightTime = AtOnce ? 0.0f : Seconds;
    m_WeightPassed = 0.0f;
    m_Weight = AtOnce ? Weight : m_Weight;
}

/** @brief The slot of the motion that is asked for, the current one first; a motion that is held at its end does not count. */
int32_t MotionChannel::FindPlayer(const MotionOrder& Order, bool& Plays) const noexcept
{
    int32_t Found = -1;

    for (int32_t Slot = 0; Slot < static_cast<int32_t>(m_Players.size()); ++Slot)
    {
        const MotionPlayer& Player = m_Players[static_cast<size_t>(Slot)];

        if (Player.IsPlaying() && Player.GetMotion() == Order.m_Motion && (Player.IsLooping() || !Player.HasEnded()))
        {
            Found = Slot;

            if (Slot == m_Current)
            {
                break;
            }
        }
    }

    Plays = Found >= 0;

    return Found;
}

/** @brief A slot without a motion, or else the one that counts least. */
int32_t MotionChannel::FindFreePlayer(void) const noexcept
{
    const auto Free = std::find_if(m_Players.begin(), m_Players.end(), [](const MotionPlayer& Player) { return !Player.IsPlaying(); });

    if (Free != m_Players.end())
    {
        return static_cast<int32_t>(Free - m_Players.begin());
    }

    const auto Least = std::min_element(m_Players.begin(), m_Players.end(), [](const MotionPlayer& Left, const MotionPlayer& Right)
                                        { return Left.GetWeight() < Right.GetWeight(); });

    return static_cast<int32_t>(Least - m_Players.begin());
}

/** @brief The first slot takes the motion at its full weight, and the others stop. */
void MotionChannel::PlayAlone(const Cmf& Motion, const MotionOrder& Order)
{
    for (MotionPlayer& Player : m_Players)
    {
        Player.Stop();
    }

    m_Players.front().Start(*m_pSkeleton, Motion, Order);
    m_Players.front().Fade(m_Players.front().GetWeight(), 1.0f, 0.0f, m_FadeCurve);
    m_Current = 0;
}

bool MotionChannel::Play(const Cmf& Motion, const MotionOrder& Order)
{
    if (!m_bEnabled || !Motion.IsValid() || m_pSkeleton == nullptr || m_Players.empty())
    {
        return false;
    }

    if (Order.m_Start == MotionOrder::Start::Carried)
    {
        if (m_pInertia != nullptr)
        {
            m_pInertia->Begin(Order.m_BlendTime);
        }

        PlayAlone(Motion, Order);

        return true;
    }

    if (Order.m_Start == MotionOrder::Start::FromKept && !m_KeptPose.empty())
    {
        std::vector<BonePose> Kept(m_KeptPose.size());
        GetPose(Kept);
        m_KeptPose = std::move(Kept);
        m_KeptTime = Order.m_BlendTime;
        m_KeptPassed = 0.0f;
        PlayAlone(Motion, Order);

        return true;
    }

    const bool Anew = Order.m_Start == MotionOrder::Start::Anew || Order.m_Start == MotionOrder::Start::FromKept;
    const bool GoesOn = Order.m_Start == MotionOrder::Start::GoOn;
    bool Plays = false;
    int32_t Slot = Anew ? -1 : FindPlayer(Order, Plays);

    if (Plays && GoesOn && Slot == m_Current)
    {
        m_Players[static_cast<size_t>(Slot)].SetLoop(Order.m_bLoops);
        m_Players[static_cast<size_t>(Slot)].SetSpeed(Order.m_Speed);

        return true;
    }

    Slot = Slot < 0 ? FindFreePlayer() : Slot;

    MotionPlayer& Player = m_Players[static_cast<size_t>(Slot)];
    const bool IsFirst = GetCurrent() == nullptr;
    const float Weight = Player.IsPlaying() ? Player.GetWeight() : 0.0f;

    if (Plays && GoesOn)
    {
        Player.SetLoop(Order.m_bLoops);
        Player.SetSpeed(Order.m_Speed);
        Player.Fade(Weight, 1.0f, Order.m_BlendTime, m_FadeCurve);
    }
    else
    {
        Player.Start(*m_pSkeleton, Motion, Order);
        Player.Fade(Weight, 1.0f, IsFirst ? 0.0f : Order.m_BlendTime, m_FadeCurve);
    }

    for (MotionPlayer& Other : m_Players)
    {
        if (&Other != &Player && Other.IsPlaying())
        {
            Other.Fade(Other.GetWeight(), 0.0f, Order.m_BlendTime, m_FadeCurve);
        }
    }

    m_Current = Slot;

    return true;
}

void MotionChannel::Advance(float Seconds) noexcept
{
    m_KeptPassed += Seconds;

    if (m_KeptPassed > m_KeptTime)
    {
        m_KeptPassed = m_KeptTime = 0.0f;
    }

    for (MotionPlayer& Player : m_Players)
    {
        Player.Advance(Seconds);
    }

    if (m_WeightTime > 0.0f)
    {
        m_WeightPassed += Seconds;
        m_Weight = m_WeightPassed < m_WeightTime ? (m_WeightTo - m_WeightFrom) * m_WeightPassed / m_WeightTime + m_WeightFrom : m_WeightTo;
        m_WeightTime = m_WeightPassed < m_WeightTime ? m_WeightTime : 0.0f;
    }

    if (m_pInertia != nullptr)
    {
        m_pInertia->Advance(Seconds);
    }
}

void MotionChannel::GetPose(std::span<BonePose> Pose)
{
    const BoneMask* Mask = m_Engine == Engine::Libtp ? &m_Mask : nullptr;
    float Total = 0.0f;

    for (const MotionPlayer& Player : m_Players)
    {
        if (!Player.IsPlaying() || Player.GetWeight() <= 0.0f)
        {
            continue;
        }

        if (Total == 0.0f)
        {
            Player.GetPose(Pose, Mask);
        }
        else
        {
            m_Other.resize(Pose.size());
            Player.GetPose(m_Other, Mask);
            Blend(Pose, m_Other, Player.GetWeight() / (Player.GetWeight() + Total), m_bWithScale);
        }

        Total += Player.GetWeight();
    }

    // DELIBERATE DIFFERENCE: 0x14083E000 leaves the caller's memory as it was when no motion counts. Ours gives the pose at rest.
    if (Total == 0.0f && m_pSkeleton != nullptr)
    {
        const std::span<const BonePose> Rest = m_pSkeleton->GetRestPose();

        for (size_t Bone = 0; Bone < Pose.size(); ++Bone)
        {
            Pose[Bone] = m_Mode == Mode::Difference || Bone >= Rest.size() ? BonePose() : Rest[Bone];
        }
    }

    if (m_KeptTime > 0.0f)
    {
        for (size_t Bone = 0; Bone < Pose.size() && Bone < m_KeptPose.size(); ++Bone)
        {
            Mix(Pose[Bone], m_KeptPose[Bone], 1.0f - m_KeptPassed / m_KeptTime, m_bWithScale);
        }
    }

    if (m_pInertia != nullptr)
    {
        m_pInertia->Apply(Pose);
    }
}

const MotionPlayer* MotionChannel::GetCurrent(void) const noexcept
{
    return m_Current >= 0 && m_Players[static_cast<size_t>(m_Current)].IsPlaying() ? &m_Players[static_cast<size_t>(m_Current)] : nullptr;
}

const Cmf& MotionChannel::GetCurrentData(void) const noexcept
{
    static const Cmf s_NoMotion;

    return m_Current >= 0 ? m_Players[static_cast<size_t>(m_Current)].GetData() : s_NoMotion;
}

K_MATH::CMatrix MotionChannel::GetRootStep(void) const noexcept
{
    const MotionPlayer* Current = GetCurrent();

    return Current != nullptr ? Current->GetRootStep() : K_MATH::CMatrix();
}

bool MotionChannel::IsPlaying(void) const noexcept
{
    return std::any_of(m_Players.begin(), m_Players.end(), [](const MotionPlayer& Player) { return Player.IsPlaying(); });
}

bool MotionChannel::HasWeightedMotion(void) const noexcept
{
    return std::any_of(m_Players.begin(), m_Players.end(),
                       [](const MotionPlayer& Player) { return Player.IsPlaying() && Player.GetWeight() > 0.0f; });
}

bool MotionChannel::HasScales(void) const noexcept
{
    return std::any_of(m_Players.begin(), m_Players.end(),
                       [](const MotionPlayer& Player) { return Player.IsPlaying() && Player.GetData().HasScales(); });
}

void MotionChannel::SetFrame(float Frame) noexcept
{
    if (m_Current >= 0)
    {
        m_Players[static_cast<size_t>(m_Current)].SetFrame(Frame);
    }
}

void MotionChannel::SetSpeed(float Speed) noexcept
{
    if (m_Current >= 0)
    {
        m_Players[static_cast<size_t>(m_Current)].SetSpeed(Speed);
    }
}

void MotionChannel::SetLoop(bool Loops) noexcept
{
    if (m_Current >= 0)
    {
        m_Players[static_cast<size_t>(m_Current)].SetLoop(Loops);
    }
}

bool MotionChannel::HasEnded(void) const noexcept
{
    // Retail looks at the slot even after its motion has stopped.
    return m_pSkeleton != nullptr && m_Current >= 0 && m_Players[static_cast<size_t>(m_Current)].HasEnded();
}

} // namespace tp::mot
