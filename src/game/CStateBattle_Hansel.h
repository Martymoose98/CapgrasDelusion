#pragma once

#include <array>
#include <cstdint>

#include "game/CActorGretel.h"
#include "game/CActorHansel.h"
#include "game/CStateMachine.h"

/** @brief What the classes 41 to 43 can do in a fight. In retail numbers from 0 to 11, and two that a message asks for; the names are ours. */
enum class HanselDeed : uint8_t
{
    Think, // whatever comes to its mind
    Stay,
    Statue,
    Approach,
    Attack,
    Guard,
    DashStab,
    ShootAtPlaces,
    ShootInRow,
    StrongAttack,
    LieDead,

    // Of the class 43 alone.
    BodyPress,
    Tornado,
    LieWithMark,
};

/**
 * @brief How the classes 41 and 42 fight. Class name from RTTI (CStateBattle_HANSEL, vtable 0x140B238D8), with a state below it for each
 * deed; those are in the source file. Not built: that one of the two makes room for the other one (messages 33 and 36, and
 * CStateBattleAroundActor_Hansel).
 */
class CStateBattle_Hansel : public CState<CActorVehicle>
{
public:
    explicit CStateBattle_Hansel(CActorHansel& Whose, HanselDeed First = HanselDeed::Think) noexcept
        : m_Whose(Whose), m_Deeds(Whose), m_First(First)
    {}

    /** @brief 0x1401DB290 (read). */
    void Enter(CActorVehicle& Who) override;
    void Exit(CActorVehicle& Who) override;

    /** @brief 0x1401C6F40 (read). It never ends by itself. */
    bool Execute(CActorVehicle& Who, float Seconds) override;
    void LastUpdate(CActorVehicle& Who) override;

    /** @brief 0x1401CF840 (read). */
    bool HandleMessage(CActorVehicle& Who, const StateMessage& Message) override;

protected:
    /** @brief 6: 0x1402B8070 (read). What it does next. */
    virtual HanselDeed Choose(CActorVehicle& Who);

    enum class Blows : uint8_t
    {
        None, // it is not its turn
        Any,
        DownFromAfar, // the one down only for somebody out of reach, whom then the ground hits
    };

    /** @brief One of three blows by chance if it reaches somebody, else it comes nearer; if it does not want to strike, that by chance. */
    HanselDeed ChooseBlow(const CActorVehicle& Who, float Distance, float Angle, float WidestAngle, Blows Which);

    CActorHansel& m_Whose;
    HanselDeed m_Deed = HanselDeed::Think; // +0x54
    CActorVehicle::MotionNumber m_Blow = CActorVehicle::MotionNumber::FirstAttack;

private:
    /** @brief While both are there: 0x1402B8180 and 0x1402B8B70 (read). */
    HanselDeed ChooseTogether(const CActorVehicle& Who, const CActor& Target);

    /** @brief In a rage, when there is no other one to wait for: 0x1402B8750 and 0x1402B8330 (read). */
    HanselDeed ChooseAlone(const CActorVehicle& Who, const CActor& Target);

    /** @brief 7: 0x1402B8F90 and 0x1401DDEA0 (read). */
    void Begin(HanselDeed New);

    CStateMachine<CActorVehicle> m_Deeds; // +0x18
    HanselDeed m_First;                   // +0x50
    float m_FrameSeconds = 0.0f;
};

/** @brief How the class 43 fights. Class name from RTTI (CStateBattle_GRETEL, vtable 0x140B21478). */
class CStateBattle_Gretel final : public CStateBattle_Hansel
{
public:
    using CStateBattle_Hansel::CStateBattle_Hansel;

protected:
    /** @brief 0x1402B5860 (read). */
    HanselDeed Choose(CActorVehicle& Who) override;

private:
    /** @brief 0x1402B5F00 and, in a rage, 0x1402B59B0 (read). */
    HanselDeed ChooseCalmly(const CActorVehicle& Who, const CActor& Target);
    HanselDeed ChooseRaging(const CActorVehicle& Who, const CActor& Target);
};
