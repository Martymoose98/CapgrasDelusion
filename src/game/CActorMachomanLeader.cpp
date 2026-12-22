#include "game/CActorMachomanLeader.h"

#include <memory>

#include "capgras/Log.h"
#include "game/CStateDamage.h"
#include "game/CStateScript.h"
#include "game/DamageInfo.h"

/**
 * @brief Does nothing. Class name from RTTI (CStateBattleEmpty_Human<CActorMachomanLeader>, 0x1401A7B70 and 0x1401A55F0): what an enemy
 * has whose numbers say that it does not fight. Here all of them have it, until CStateBattle_MML is built.
 */
class CStateBattleEmpty_Human final : public CState<CActorVehicle>
{
public:
    using CState::CState;

    void Enter(CActorVehicle& Who) override { Who.StandIdly(); }

    bool Execute(CActorVehicle& /*Who*/, float /*Seconds*/) override
    {
        capgras::NotBuilt(0x1401FB360, "what the large shades do by themselves: they stand until they are hit");

        return false;
    }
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
            m_Machine.Change<CStateBattleEmpty_Human>();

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

    SetKind(Kind_Enemy);
    m_WaistOffset = { 0.0f, kWaistHeight, 0.0f };
    m_HitRadius = 1.0f;
}

void CActorMachomanLeader::Begin(void)
{
    m_Wishes.SetGlobal(std::make_unique<CStateGlobal_MML>(m_Wishes));
    m_Wishes.SetCurrent(std::make_unique<CStateBattleEmpty_Human>());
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
