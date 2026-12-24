#include "game/ActorFace.h"

#include <algorithm>

#include "game/GameRandom.h"
#include "game/MotionWork.h"

namespace snow
{

using tp::mot::BoneMask;
using tp::mot::Cjf;
using tp::mot::MotionChannel;
using tp::mot::MotionOrder;
using tp::mot::MotionPackages;
using tp::mot::MotionPlayer;

static constexpr float kSecondsPerFrame = 1.0f / 60.0f;

void ActorFace::Create(const FaceSpec* pSpec, const MotionWork& Names)
{
    m_bIsActive = false;
    m_bIsInScene = false;
    m_Reasons.reset();
    m_Asked.fill(Look::None);

    for (auto& Motions : m_Looks)
    {
        Motions.fill(MotionPackages::kNoMotion);
    }

    const Cjf* const pSkeleton = m_Motion.GetSkeleton();

    if (pSpec == nullptr || pSkeleton == nullptr || pSkeleton->FindBone("Head") == Cjf::kNoBone)
    {
        return;
    }

    for (size_t Which = 0; Which < FaceSpec::kLooks; ++Which)
    {
        for (size_t Choice = 0; Choice < FaceSpec::kChoices; ++Choice)
        {
            m_Looks[Which][Choice] = Names.Find(pSpec->m_Looks[Which].m_Names[Choice].Get());
        }
    }

    SetUp(kChannelOfFace, "Head", false, 1.0f);
    SetUp(kChannelOfJaw, "Jaw", true, 0.0f);
    m_bIsActive = true;
    Reset();
}

/** @brief The channel moves only what hangs on a bone, and takes the place of what is below. */
void ActorFace::SetUp(int32_t Channel, const char* Bone, bool WithBone, float Weight)
{
    MotionChannel* const pChannel = m_Motion.GetChannel(Channel);
    const Cjf& Skeleton = *m_Motion.GetSkeleton();
    const int32_t Top = Skeleton.FindBone(Bone);

    if (pChannel == nullptr)
    {
        return;
    }

    BoneMask Mask;

    if (Top != Cjf::kNoBone)
    {
        for (const int32_t Below : Skeleton.GetBranch(Top))
        {
            Mask.set(static_cast<size_t>(Below), WithBone || Below != Top);
        }
    }

    pChannel->SetMode(MotionChannel::Mode::Replace);
    pChannel->SetWeight(Weight, 0.0f);
    pChannel->SetMask(Mask);
}

void ActorFace::Reset(void)
{
    m_Asked.fill(Look::None);
    Ask(Asker::State, Look::Usual, { .m_BlendFrames = 0.0f });
    m_OfState = Look::Usual;
    m_bIsStateNew = false;

    if (m_bIsActive && m_Reasons.any())
    {
        m_Reasons.reset();
        SetJawWeight(0.0f, 0.0f);
    }
}

void ActorFace::SetInScene(bool Value)
{
    if (!m_bIsActive)
    {
        return;
    }

    m_bIsInScene = Value;

    if (!Value)
    {
        m_bIsStateNew = true;

        return;
    }

    Reset();
    m_Motion.GetChannel(kChannelOfFace)->Stop();
}

void ActorFace::Ask(Asker Who, Look Wanted, const Order& How)
{
    static constexpr float kUsualFrames = 10.0f; // 0x140AC06B0

    if (!m_bIsActive)
    {
        return;
    }

    const size_t Place = static_cast<size_t>(Who);
    m_Asked[Place] = Wanted;

    if (Wanted == Look::None || std::any_of(m_Asked.begin(), m_Asked.begin() + Place, [](Look Other) { return Other != Look::None; }))
    {
        return;
    }

    if (m_Looks[static_cast<size_t>(Wanted)][0] == MotionPackages::kNoMotion)
    {
        m_Asked[Place] = Look::Usual;
        Wanted = Look::Usual;
    }

    const auto& Choices = m_Looks[static_cast<size_t>(Wanted)];
    const bool HasTwo = Choices[1] != MotionPackages::kNoMotion;
    const bool TakesSecond = HasTwo && (How.m_Choice < 0 ? (GameRandom::Get() & 1) != 0 : How.m_Choice > 0);
    const int32_t Motion = Choices[TakesSecond ? 1 : 0];
    const MotionChannel& Channel = *m_Motion.GetChannel(kChannelOfFace);
    const MotionPlayer* const pNow = Channel.GetCurrent();

    if (Motion == MotionPackages::kNoMotion || (pNow != nullptr && pNow->GetMotion() == Motion && !Channel.HasEnded()))
    {
        return;
    }

    MotionOrder Order;
    Order.m_Motion = Motion;
    Order.m_BlendTime = (How.m_BlendFrames < 0.0f ? kUsualFrames : How.m_BlendFrames) * kSecondsPerFrame;
    Order.m_bLoops = true;
    Order.m_Frame = std::max(How.m_StartFrame, 0.0f);
    m_Motion.Play(kChannelOfFace, Order);
}

void ActorFace::Update(Look OfState)
{
    // As long as an action asks for a look nobody looks how things are.
    if (!m_bIsActive || m_bIsInScene || m_Asked[static_cast<size_t>(Asker::Action)] != Look::None)
    {
        return;
    }

    if (OfState != m_OfState || m_bIsStateNew)
    {
        Ask(Asker::State, OfState);
        m_OfState = OfState;
        m_bIsStateNew = false;
    }
}

void ActorFace::Speak(Reason Why, float Frames)
{
    if (!m_bIsActive)
    {
        return;
    }

    const bool SpokeBefore = m_Reasons.any();
    m_Reasons.set(static_cast<size_t>(Why));

    if (SpokeBefore)
    {
        return;
    }

    SetJawWeight(1.0f, Frames * kSecondsPerFrame);

    MotionOrder Order;
    Order.m_Motion = GetMotionOf(Look::Speaks, 0);
    Order.m_BlendTime = Frames * kSecondsPerFrame;
    Order.m_bLoops = true;
    Order.m_Start = MotionOrder::Start::GoOn;

    if (Order.m_Motion != MotionPackages::kNoMotion)
    {
        m_Motion.Play(kChannelOfJaw, Order);
    }
}

void ActorFace::FallSilent(Reason Why, float Frames)
{
    if (!m_bIsActive || m_Reasons.none())
    {
        return;
    }

    m_Reasons.reset(static_cast<size_t>(Why));

    if (m_Reasons.none())
    {
        SetJawWeight(0.0f, Frames * kSecondsPerFrame);
    }
}

void ActorFace::SetJawWeight(float Weight, float Seconds) noexcept
{
    if (MotionChannel* const pJaw = m_Motion.GetChannel(kChannelOfJaw))
    {
        pJaw->SetWeight(Weight, Seconds);
    }
}

} // namespace snow
