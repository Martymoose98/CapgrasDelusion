#include "game/CActorMachomanLeader.h"

#include <memory>

#include "game/CStateBattle.h"
#include "game/CStateDamage.h"
#include "game/CStateScript.h"
#include "game/DamageInfo.h"
#include "game/GameRandom.h"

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

/** @brief Hears what no other state has heard. Class name from RTTI; 0x1402D8CF0 and 0x1401FE080 (read), but for the calls to battle. */
class CStateGlobal_MML final : public CState<CActorVehicle>
{
public:
    explicit CStateGlobal_MML(CStateMachine<CActorVehicle>& Machine) noexcept : m_Machine(Machine) {}

    bool Execute(CActorVehicle& /*Who*/, float /*Seconds*/) override { return false; }

    bool HandleMessage(CActorVehicle& Who, const StateMessage& Message) override
    {
        switch (Message.m_Number)
        {
        case StateMessage::kHurt:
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
                m_Machine.Change<CStateBattle_MML>();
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
        const bool Shows = Number != StateMessage::kHurt || Who.IsLying() || IsMagic || Result.m_LostLife >= Who.GetLifeToFlinch();

        if (Shows)
        {
            m_Machine.Change<CStateDamage_Human>(Result, Who);
        }
    }

    CStateMachine<CActorVehicle>& m_Machine;
};

CActorMachomanLeader::CActorMachomanLeader(void) : m_Wishes(*this)
{
    static constexpr float kWaistHeight = 1.3f; // 0x140B2C2E0
    static constexpr float kKilograms = 100.0f; // 0x1401FD120

    SetKind(Kind_Enemy);
    m_WaistOffset = { 0.0f, kWaistHeight, 0.0f };
    m_Radius = 1.0f;
    m_HitRadius = 1.0f;
    m_Weight = kKilograms;

    // 0x1401FBD30 (read).
    GetNumbers().SetDistances({ .m_AttackReach = 4.0f, .m_Roll_maybe = 8.0f, .m_Dash = 10.0f, .m_Far = 40.0f });
}

bool CActorMachomanLeader::GetAttackHits(CAttacker::Hits& Hits, MotionNumber Motion, float Frame) const
{
    static constexpr int32_t kGrip = 0; // of its weapon, and
    static constexpr int32_t kEnd = 1;
    static constexpr int32_t kBody = 200; // the places of the last two are named by their numbers only
    static constexpr int32_t kOther = 300;
    static constexpr int32_t kBalls = 3;
    static constexpr uint32_t kMiddle = DamageFlag_Middle | DamageFlag_Unknown200;

    const Param::ParameterSetAccessor* const pNumbers = GetParameters();
    const auto IsIn = [Frame](float From, float To) { return Frame >= From && Frame <= To; };
    EnemyHit& Hit = Hits[0];

    if (pNumbers == nullptr)
    {
        return false;
    }

    Hit.m_Life = pNumbers->GetAttack();
    Hit.m_Guard = pNumbers->GetGuardAttack();
    Hit.m_ThrowForce = GameRandom::GetFloat(0.5f, 0.75f);
    Hit.m_FirstPart = kGrip;
    Hit.m_LastPart = kEnd;
    Hit.m_BallCount = kBalls;

    const auto Strengthen = [&Hit](float Factor) { Hit.m_Life = static_cast<int32_t>(static_cast<float>(Hit.m_Life) * Factor); };

    switch (static_cast<int32_t>(Motion) - static_cast<int32_t>(MotionNumber::FirstAttack))
    {
    case 0:
        Hit.m_Flags = kMiddle;

        return IsIn(120.0f, 130.0f);

    case 1:
        Hit.m_Flags = kMiddle;
        Hit.m_FirstPart = kOther;

        return IsIn(83.0f, 104.0f);

    case 2:
        Hit.m_Flags = kMiddle;

        return IsIn(83.6f, 105.0f);

    case 3:
        if (IsIn(123.0f, 128.5f))
        {
            Hit.m_Flags = DamageFlag_Unknown200;
            Hit.m_FirstPart = kBody;
            Hit.m_LastPart = EnemyHit::kNoPart;
            Hit.m_BallCount = 1;
            Hit.m_Radius = 0.8f;

            return true;
        }

        Hit.m_Flags = kMiddle;

        return IsIn(167.0f, 174.0f);

    case 4: // while it runs into somebody
        Hit.m_Flags = DamageFlag_Heavy;
        Hit.m_FirstPart = EnemyHit::kNoPart;
        Hit.m_LastPart = EnemyHit::kNoPart;
        Hit.m_Radius = 1.5f;
        Strengthen(1.2f);

        return IsIn(60.0f, 140.0f);

    case 5:
        Hit.m_Flags = DamageFlag_ThrowsFar;
        Strengthen(1.5f);

        return IsIn(190.0f, 248.0f);

    default:
        return false;
    }
}

void CActorMachomanLeader::Begin(void)
{
    m_Wishes.SetGlobal(std::make_unique<CStateGlobal_MML>(m_Wishes));
    m_Wishes.SetCurrent(std::make_unique<CStateBattleEmpty_Human>());
    m_Wishes.HandleMessage({ GetHandle(), GetHandle(), StateMessage::kBackToOwnState });
}

bool CActorMachomanLeader::IsLed(void) const noexcept
{
    return dynamic_cast<const CStateScript_Human*>(m_Wishes.GetCurrent()) != nullptr;
}

bool CActorMachomanLeader::ExecuteFourth(float Seconds)
{
    m_Wishes.Execute(Seconds);

    return CActorHuman::ExecuteFourth(Seconds) && !HasVanished();
}

void CActorMachomanLeader::UpdateModel(float Seconds)
{
    m_Wishes.LastUpdate(Seconds);
    CActorHuman::UpdateModel(Seconds);
}
