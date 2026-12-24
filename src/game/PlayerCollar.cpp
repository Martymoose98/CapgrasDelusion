#include "game/PlayerCollar.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "game/BulletMan.h"

namespace snow
{

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;
using tp::mot::Cjf;

static constexpr float kPi = std::numbers::pi_v<float>;
static constexpr float kRadiansPerDegree = kPi / 180.0f;

static constexpr int32_t kAxisX = 0;
static constexpr int32_t kAxisY = 1;
static constexpr int32_t kAxisZ = 2;

void PlayerCollar::SetUp(const ActorMotion& Motion) noexcept
{
    const Cjf* const pSkeleton = Motion.GetSkeleton();
    const auto Find = [pSkeleton](const char* Name) { return pSkeleton != nullptr ? pSkeleton->FindBone(Name) : Cjf::kNoBone; };

    m_Head = Find("HEAD");
    m_Sides = {};
    m_Sides[0].m_Bone = Find("LeftCollar");
    m_Sides[0].m_Sign = -1.0f;
    m_Sides[1].m_Bone = Find("RightCollar");
}

PlayerCollar::Turn PlayerCollar::GetGoal(float Above, float Aside) noexcept
{
    static constexpr float kNear = -5.0f * kRadiansPerDegree; // turned further away the head leaves this side alone
    static constexpr float kFar = 20.0f * kRadiansPerDegree;
    static constexpr float kOpenAtNear = -30.0f * kRadiansPerDegree;
    static constexpr float kOpenAtFar = 30.0f * kRadiansPerDegree;
    static constexpr float kLeastShare = 0.01f;

    // From how low on the head pushes it down, and from where on as far as it goes.
    static constexpr float kBeginsAtNear = -15.0f * kRadiansPerDegree;
    static constexpr float kBeginsAtFar = -5.0f * kRadiansPerDegree;
    static constexpr float kLowest = -25.0f * kRadiansPerDegree;
    static constexpr float kMostDown = 85.0f * kRadiansPerDegree;

    const bool IsNear = Aside > kNear;
    const float Share = IsNear ? std::min((Aside - kNear) / (kFar - kNear), 1.0f) : 0.0f;
    const float Begins = kBeginsAtNear + (kBeginsAtFar - kBeginsAtNear) * Share;
    Turn Goal;

    if (IsNear)
    {
        Goal.m_Open = kOpenAtNear + (kOpenAtFar - kOpenAtNear) * Share;
    }

    if (Above < Begins)
    {
        const float Part = std::min((Begins - Above) / (Begins - kLowest), 1.0f);
        Goal.m_Down = (IsNear ? Share : kLeastShare) * Part * kMostDown;
    }

    return Goal;
}

void PlayerCollar::Update(float Seconds, ActorMotion& Motion) noexcept
{
    if (m_Head == Cjf::kNoBone)
    {
        return;
    }

    const auto GetPitch = [](const CVector& Way) { return std::atan2(-Way.m_Y, std::hypot(Way.m_X, Way.m_Z)); };
    const auto GetYaw = [](const CVector& Way) { return std::atan2(Way.m_X, Way.m_Z); };
    const auto Wrap = [](float Angle) { return std::remainder(Angle, 2.0f * kPi); };
    const CVector Face = Motion.GetBoneMatrix(m_Head).GetColumn(kAxisY);

    for (Side& Which : m_Sides)
    {
        CMatrix* const pLocal = Which.m_Bone != Cjf::kNoBone ? Motion.ChangeLocalMatrix(Which.m_Bone) : nullptr;

        if (pLocal == nullptr)
        {
            continue;
        }

        const CVector Own = Motion.GetBoneMatrix(Which.m_Bone).GetColumn(kAxisX);
        const Turn Goal = GetGoal(Wrap(GetPitch(Own) - GetPitch(Face)), Wrap(GetYaw(Own) - GetYaw(Face)) * Which.m_Sign);

        Which.m_Down.SetTarget(Goal.m_Down * Which.m_Sign);
        Which.m_Open.SetTarget(Goal.m_Open * Which.m_Sign);
        Which.m_Down.Update(Seconds);
        Which.m_Open.Update(Seconds);

        *pLocal = BulletMan::TurnAbout(*pLocal, kAxisZ, Which.m_Down.Get());
        *pLocal = BulletMan::TurnAbout(*pLocal, kAxisX, Which.m_Open.Get());
    }
}

} // namespace snow
