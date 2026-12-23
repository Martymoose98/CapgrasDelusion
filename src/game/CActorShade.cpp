#include "game/CActorShade.h"

#include <memory>

#include "game/CStateDamage.h"
#include "game/CStateScript.h"
#include "game/GameRandom.h"
#include "game/DamageInfo.h"
#include "game/HitBlood.h"

/**
 * @brief Does nothing. Class name from RTTI (CStateBattleEmpty_Human<CActorMachomanLeader>, 0x1401A7B70 and 0x1401A55F0): what an enemy
 * has whose numbers say that it does not fight.
 */
class CStateBattleEmpty_Human final : public CState<CActorVehicle>
{
public:
    using CState::CState;

    void Enter(CActorVehicle& Who) override { Who.StandIdly(); }

    bool Execute(CActorVehicle& /*Who*/, float /*Seconds*/) override { return false; }
};

/**
 * @brief Its blow was turned back: it staggers for a motion. Class name from RTTI, 0x1401CDD90 and 0x1401A68F0 (read). Retail also forgets
 * what pushes it (0x1400DC340); nothing does here yet.
 */
class CStateFlick_Human final : public CState<CActorVehicle>
{
public:
    using CState::CState;

    void Enter(CActorVehicle& Who) override
    {
        static constexpr float kBlendSeconds = 0.1f;

        Who.PlayNumber(CActorVehicle::MotionNumber::Flick, { .m_BlendSeconds = kBlendSeconds, .m_bLoops = false, .m_bAnew = true });
    }

    bool Execute(CActorVehicle& Who, float /*Seconds*/) override
    {
        if (Who.HasMotionEnded())
        {
            StateMessages::GetInstance().Send(StateMessage::kBackToOwnState, Who, Who);
        }

        return false;
    }
};

/**
 * @brief Hears what no other state has heard: CStateGlobal_MML, _SMS, _SMA, _SMM and _FMP in retail. 0x1402D8CF0, 0x1402FA390, 0x1402F35F0
 * and 0x1401FE080 (read), but for the calls to battle, and for the armour that keeps an actor from flinching for a time (its timer 2).
 */
class CStateGlobal_Shade final : public CState<CActorVehicle>
{
public:
    CStateGlobal_Shade(CStateMachine<CActorVehicle>& Machine, CActorShade& Whose) noexcept : m_Machine(Machine), m_Whose(Whose) {}

    bool Execute(CActorVehicle& /*Who*/, float /*Seconds*/) override { return false; }

    bool HandleMessage(CActorVehicle& Who, const StateMessage& Message) override
    {
        switch (Message.m_Number)
        {
        case StateMessage::kHurt:
            snow::HitBlood::GetInstance().OnEnemyHurt(Who, *static_cast<const DamageResult*>(Message.m_pDetails));
            [[fallthrough]];

        case StateMessage::kGuardHeld:
        case StateMessage::kGuardBroken:
            TakeBlow(Who, Message.m_Number, *static_cast<const DamageResult*>(Message.m_pDetails));

            return true;

        case StateMessage::kBackToOwnState:
            if (Who.GetHabits().m_Eagerness < 0.0f)
            {
                m_Machine.Change<CStateBattleEmpty_Human>();
            }
            else
            {
                m_Whose.StartBattle(m_Machine);
            }

            return true;

        case StateMessage::kDies:
            m_Machine.Change<CStateDead_Human>(Who);

            return true;

        case StateMessage::kTurnedBack:
            if (Who.IsAlive())
            {
                m_Machine.Change<CStateFlick_Human>();
            }

            return true;

        case StateMessage::kStartScript:
            m_Machine.SetCurrent(std::make_unique<CStateScript_Human>()); // at once: what it shall do follows in the same frame

            return true;

        default:
            return false;
        }
    }

private:
    void TakeBlow(CActorVehicle& Who, int32_t Number, const DamageResult& Result)
    {
        if (!Who.IsAlive())
        {
            m_Machine.Change<CStateDead_Human>(Who);

            return;
        }

        // Small blows hurt, but it does not show.
        const bool IsMagic = Result.m_pHit != nullptr && Result.m_pHit->Has(DamageFlag_Magic_maybe);
        const bool Shows = m_Whose.FlinchesAlways() || Number != StateMessage::kHurt || Who.IsLying() || IsMagic ||
                           Result.m_LostLife >= Who.GetLifeToFlinch();

        if (Shows)
        {
            m_Machine.Change<CStateDamage_Human>(Result, Who);
        }
    }

    CStateMachine<CActorVehicle>& m_Machine;
    CActorShade& m_Whose;
};

CActorShade::CActorShade(const Build& Numbers) : m_Wishes(*this)
{
    SetKind(Kind_Enemy);
    m_WaistOffset = { 0.0f, Numbers.m_WaistHeight, 0.0f };
    m_Radius = Numbers.m_Radius;
    m_HitRadius = Numbers.m_HitRadius;
    m_Weight = Numbers.m_Weight;
    SetBulk(Numbers.m_Bulk);
    GetNumbers().SetDistances(Numbers.m_Distances);
}

void CActorShade::Begin(void)
{
    m_Start = GetPosition();
    m_Wishes.SetGlobal(std::make_unique<CStateGlobal_Shade>(m_Wishes, *this));
    m_Wishes.SetCurrent(std::make_unique<CStateBattleEmpty_Human>());
    m_Wishes.HandleMessage({ GetHandle(), GetHandle(), StateMessage::kBackToOwnState });
}

bool CActorShade::IsLed(void) const noexcept { return dynamic_cast<const CStateScript_Human*>(m_Wishes.GetCurrent()) != nullptr; }

int32_t CActorShade::HandleMessage(const ActorMessage& Message)
{
    if (Message.m_Number != ActorMessage::kGuardedInTime)
    {
        return CActorHuman::HandleMessage(Message);
    }

    StateMessages::GetInstance().Send(StateMessage::kTurnedBack, Message.m_pFrom != nullptr ? *Message.m_pFrom : *this, *this);

    return 1;
}

bool CActorShade::ExecuteFourth(float Seconds)
{
    if (!IsToCome())
    {
        m_Wishes.Execute(Seconds);
    }

    return CActorHuman::ExecuteFourth(Seconds) && !HasVanished();
}

void CActorShade::UpdateModel(float Seconds)
{
    m_Wishes.LastUpdate(Seconds);
    CActorHuman::UpdateModel(Seconds);
}

EnemyHit CActorShade::MakeHit(int32_t FirstPart, int32_t LastPart, int32_t BallCount) const
{
    static constexpr float kLeastThrow = 0.5f; // 0x1401ABFC0
    static constexpr float kMostThrow = 0.75f;

    EnemyHit Hit;
    Hit.m_ThrowForce = GameRandom::GetFloat(kLeastThrow, kMostThrow);
    Hit.m_FirstPart = FirstPart;
    Hit.m_LastPart = LastPart;
    Hit.m_BallCount = BallCount;

    if (const Param::ParameterSetAccessor* const pNumbers = GetParameters())
    {
        Hit.m_Life = pNumbers->GetAttack();
        Hit.m_Guard = pNumbers->GetGuardAttack();
    }

    return Hit;
}
