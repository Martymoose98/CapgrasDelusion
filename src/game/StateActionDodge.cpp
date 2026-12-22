#include "game/StateActionDodge.h"

#include <cmath>
#include <numbers>
#include <string>

#include "game/ActorActionBody.h"
#include "game/CCamera.h"
#include "game/PlayableManager.h"
#include "game/PlayerSpec.h"
#include "game/ScriptCallbacks.h"

namespace snow
{

using tp::K_MATH::CVector;
using tp::K_MATH::DotProduct;

static constexpr int32_t kFront = 0;
static constexpr int32_t kBack = 1;
static constexpr int32_t kLeft = 2;
static constexpr int32_t kRight = 3;

int32_t StateActionDodge::FindSide(void) const noexcept
{
    static constexpr float kFrontWidth = 1.09956f; // 0x140C3028C, when the file is not there

    const tp::K_MATH::CMatrix& Place = m_Actor.GetMatrix();
    const CVector Forward = Place.GetColumn(tp::K_MATH::kForwardColumn);
    const float Ahead = DotProduct(Forward, m_Stick);
    const float Aside = DotProduct(Place.GetColumn(0), m_Stick);
    const int32_t LeftOrRight = Aside <= 0.0f ? kRight : kLeft;

    if (std::fabs(Ahead) < std::fabs(Aside))
    {
        return LeftOrRight;
    }

    if (Ahead < 0.0f)
    {
        return kBack;
    }

    // The front is narrower than the other three.
    const PlayerCommonSpec* const pCommon = PlayableManager::GetInstance().FindCommonSpec();
    const float Width = pCommon != nullptr ? pCommon->m_DodgeFrontWidth : kFrontWidth;
    const float Angle = std::remainder(CCamera::GetYawOf(m_Stick) - CCamera::GetYawOf(Forward), 2.0f * std::numbers::pi_v<float>);

    return std::fabs(Angle) > Width / 2.0f ? LeftOrRight : kFront;
}

void StateActionDodge::OnStart(void)
{
    static constexpr uint8_t kKaine = 4;
    static constexpr int32_t kMessage = 216;         // for the map's script,
    static constexpr int32_t kMessageOnGround = 471; // and one more unless it is in the air
    static constexpr const char* kSides[] = { "_f", "_b", "_l", "_r" };

    ActionStateController& Controller = m_Actor.GetController();
    const bool IsKaine = m_Actor.GetPlayerNumber() == kKaine;
    const bool IsOnGround = m_Actor.GetAirTime() <= 0.0f;
    std::string Name = Controller.m_bDashes ? "dashdodge" : "dodge";

    if (DotProduct(m_Stick, m_Stick) > 0.0f)
    {
        m_Side = FindSide();
        Name += kSides[m_Side];

        if (IsKaine && m_Side == kBack)
        {
            m_Actor.SetYaw(CCamera::GetYawOf(m_Stick * -1.0f));
        }
    }
    else
    {
        m_Side = kBack;
        Name += "_n";

        if (!IsKaine && IsOnGround)
        {
            m_Actor.SetYaw(CCamera::GetYawOf(m_Actor.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn) * -1.0f));
        }
    }

    SetName(Name);
    TakeBody();
    Controller.m_DashTime = 0.0f;
    Controller.m_bDashes = m_Actor.CanDash();
    Controller.m_Setting = Controller.m_bDashes ? MoveSetting::Dash : MoveSetting::Run;
    StateActionSequential::OnStart();
    ScriptCallbacks::GetInstance().AnnounceMessage(kMessage);

    if (IsOnGround)
    {
        ScriptCallbacks::GetInstance().AnnounceMessage(kMessageOnGround);
    }
}

void StateActionDodge::OnEnd(void)
{
    ActionStateController& Controller = m_Actor.GetController();

    if (Controller.m_bDashes)
    {
        Controller.m_GoOnAfter = GoOn::Anew;
        Controller.m_DodgedTo = m_Side;
    }
}

} // namespace snow
