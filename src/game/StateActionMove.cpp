#include "game/StateActionMove.h"

#include <algorithm>
#include <cmath>
#include <memory>

#include "capgras/Log.h"
#include "game/ActorActionBody.h"

namespace snow
{

void StickHistory::Add(const StickInput& Stick, float Speed, bool Counts, float Seconds)
{
    if (m_Samples.size() == kSamples)
    {
        m_Samples.pop_back();
    }

    m_Time += Seconds;
    m_Samples.push_front({ Stick, m_Time, Speed, Counts });
}

/** @brief The angle between two directions of the stick, or nothing when one of them is none. */
static std::optional<float> GetAngle(const StickInput& Left, const StickInput& Right) noexcept
{
    const float Lengths = std::hypot(Left.m_X, Left.m_Y) * std::hypot(Right.m_X, Right.m_Y);

    if (Lengths <= 0.0f)
    {
        return std::nullopt;
    }

    return std::acos(std::clamp((Left.m_X * Right.m_X + Left.m_Y * Right.m_Y) / Lengths, -1.0f, 1.0f));
}

std::optional<StickThrow> StickHistory::Find(const RunStage& Stage, float LeastLength) const noexcept
{
    if (m_Samples.empty() || std::hypot(m_Samples.front().m_Stick.m_X, m_Samples.front().m_Stick.m_Y) <= LeastLength)
    {
        return std::nullopt;
    }

    const StickInput& Now = m_Samples.front().m_Stick;

    for (size_t Index = 1; Index < m_Samples.size() && m_Time - m_Samples[Index].m_Time <= Stage.m_TurnRoundTime; ++Index)
    {
        const Sample& Before = m_Samples[Index];
        const StickInput& From = Before.m_Stick;

        if (!Before.m_bCounts || Before.m_Speed < Stage.m_TurnRoundSpeed || From.m_X * Now.m_X + From.m_Y * Now.m_Y >= 0.0f)
        {
            continue;
        }

        // All that came after it has to lie on the way through the middle.
        const StickInput Back = { -From.m_X, -From.m_Y };
        const auto IsOnWay = [&](const Sample& Each)
        {
            const std::optional<float> Angle = GetAngle(Back, { Each.m_Stick.m_X - From.m_X, Each.m_Stick.m_Y - From.m_Y });

            return Angle.has_value() && *Angle <= Stage.m_TurnRoundAngle * 0.5f;
        };

        if (std::all_of(m_Samples.begin(), m_Samples.begin() + static_cast<ptrdiff_t>(Index), IsOnWay))
        {
            return StickThrow{ From, Now };
        }
    }

    return std::nullopt;
}

/** @brief Whoever only moves can do anything else at any time; but blows for which a button is held come out of others. */
static void AllowWishes(ActionCancel& Cancel) noexcept
{
    using By = ActionCancel::By;
    using What = ActionCancel::What;

    Cancel.Set(What::Everything, By::Both, true);
    Cancel.Set(What::Light, By::Held, false);
    Cancel.Set(What::Heavy, By::Held, false);

    for (const What Moving : { What::Move, What::Fall, What::Jump, What::OnGround })
    {
        Cancel.Set(Moving, By::Both, false);
    }
}

void StateActionMove::OnStart(void)
{
    ActionStateController& Controller = m_Actor.GetController();
    Controller.m_BodyUse = BodyUse::Mode;
    Controller.m_bBeginsAgain = true;
    m_bShowsFast = m_Actor.IsFastDash();
    AllowWishes(Controller.m_Cancel);

    if (Controller.m_Side != ActionStateController::kFront && Controller.m_Mode == MoveMode::Brake)
    {
        Controller.m_PreviousMode = MoveMode::Brake;
        Controller.m_Mode = MoveMode::Stand;
        Controller.m_ModeTime = 0.0f;
    }

    Controller.m_Side = ActionStateController::kFront;
    Controller.m_GoOn = Controller.m_GoOnAfter;
}

void StateActionMove::OnEnd(void)
{
    ActionStateController& Controller = m_Actor.GetController();
    Controller.m_GoOnAfter = GoOn::Anew;
    Controller.m_RunTime = 0.0f;
}

template <typename Turn>
void StateActionMove::LookForTurn(StickHistory& History, const RunStage& Stage, bool IsMoving, bool IsOn, float Seconds)
{
    if (Stage.m_TurnRoundSpeed <= 0.0f || Stage.m_TurnRoundTime <= 0.0f)
    {
        return;
    }

    if (!IsMoving && !IsOn)
    {
        History.Clear();

        return;
    }

    History.Add(m_Actor.GetRawStick(), tp::K_MATH::GetLength(m_Actor.GetSpeedVector()), IsMoving, Seconds);

    if (!History.Find(Stage, 0.0f).has_value())
    {
        return;
    }

    // It is on its way to the other side: until it is out far enough, the actor does not follow it.
    m_Actor.SetRateForFrame(Rate::Stick, 0.0f);

    if (const std::optional<StickThrow> Throw = History.Find(Stage, Stage.m_TurnRoundStick))
    {
        m_Actor.RequestState(std::make_unique<Turn>(m_Actor, *Throw));
    }
}

bool StateActionMove::Update(float Seconds)
{
    ActionStateController& Controller = m_Actor.GetController();
    const MoveMode Mode = Controller.m_Mode;
    const RunnerSpec& Spec = m_Actor.GetRunnerSpec();
    const bool Brakes = Mode == MoveMode::Brake;

    LookForTurn<StateActionRunTurn>(m_RunHistory, Spec.m_Run, Mode == MoveMode::Run || Mode == MoveMode::Land, Brakes, Seconds);
    LookForTurn<StateActionDashTurn>(m_DashHistory, m_Actor.GetDashStage(),
                                     Mode == MoveMode::Dash || (Controller.m_bDashes && Mode == MoveMode::Land),
                                     Controller.m_bDashes && Brakes, Seconds);

    // Retail also asks whether it may at all: not in some scenes, nor while magic is held.
    if (m_Actor.DashesByItself() && Mode == MoveMode::Run)
    {
        Controller.m_RunTime += Seconds;
    }
    else
    {
        Controller.m_RunTime = 0.0f;
        Controller.m_bDashMayBegin = false;
    }

    return false;
}

void StateActionMove::LastUpdate(float /*Seconds*/)
{
    ActionStateController& Controller = m_Actor.GetController();
    const RunnerSpec& Spec = m_Actor.GetRunnerSpec();

    if (m_Actor.IsFastDash() != m_bShowsFast)
    {
        m_bShowsFast = !m_bShowsFast;
        capgras::NotBuilt(0x1406A2D10, "what is seen and heard of a fast dash");
    }
    else if (Spec.m_DashTime > 0.0f && Controller.m_bDashMayBegin && Controller.m_RunTime >= Spec.m_DashTime)
    {
        Controller.m_bDashes = true;
        Controller.m_RunTime = 0.0f;
        Controller.m_DashTime = 0.0f;
        capgras::NotBuilt(0x1406A2A10, "what is seen and heard when a run becomes a dash");
    }

    Controller.m_bDashMayBegin = false;
}

} // namespace snow
