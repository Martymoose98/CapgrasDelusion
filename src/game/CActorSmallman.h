#pragma once

#include "game/CActorShade.h"

/**
 * @brief The small shades. Class names from RTTI, where each has a class of its own with the same sizes (0x14022A0B0, read). The name of
 * this base is ours.
 */
class CActorSmallman : public CActorShade
{
protected:
    explicit CActorSmallman(const CParamSetForVehicle::Distances& Reaches);

    /** @brief A thrower's one blow with what it holds: motion 68. */
    static bool IsBlowOfThrower(MotionNumber Motion, float Frame, float From, float To) noexcept;
};

/** @brief With a sword: SMS010 and SMS020, and as a class number of its own LMM010 to LMM013. Built so far: seven blows, being hit, dying. */
class CActorSmallmanSword final : public CActorSmallman
{
public:
    /** @brief 0x140241FC0 (read). */
    CActorSmallmanSword(void);

    /** @brief 331: 0x140242A70 (read). */
    bool GetAttackHits(CAttacker::Hits& Hits, MotionNumber Motion, float Frame) const override;

    /** @brief 332: 0x140242CF0 (run in an emulator). */
    bool GetAttackTrails(CAttacker::Trails& Trails, MotionNumber Motion) const override;

    void StartBattle(CStateMachine<CActorVehicle>& Wishes) override;

protected:
    /** @brief In 0x1402FA390 (read). */
    bool FlinchesAlways(void) const noexcept override { return true; }
};

/** @brief With nothing but its hands and feet: SMG010 and SMG020. Built so far: six blows, being hit, dying. */
class CActorSmallmanGrapple final : public CActorSmallman
{
public:
    /** @brief 0x140234550 (read). */
    CActorSmallmanGrapple(void);

    /** @brief 331: 0x140234FD0 (read). */
    bool GetAttackHits(CAttacker::Hits& Hits, MotionNumber Motion, float Frame) const override;

    void StartBattle(CStateMachine<CActorVehicle>& Wishes) override;
};

/** @brief With a bow or something to throw: SMA010 and SMA020. Built so far: the blow for whoever is next to it, being hit, dying. */
class CActorSmallmanArcher final : public CActorSmallman
{
public:
    /** @brief 0x14022D910 (read). */
    CActorSmallmanArcher(void);

    /** @brief 331: 0x14022E3E0 (read), but for the effect of what it throws. */
    bool GetAttackHits(CAttacker::Hits& Hits, MotionNumber Motion, float Frame) const override;

    /** @brief 332: 0x14022E520 (run in an emulator). */
    bool GetAttackTrails(CAttacker::Trails& Trails, MotionNumber Motion) const override;
    const char* GetOwnMotionName(MotionNumber Number) const noexcept override;

    void StartBattle(CStateMachine<CActorVehicle>& Wishes) override;
};

/** @brief With magic: SMM010 and SMM020. Built so far: the same as of the archer. */
class CActorSmallmanMagic final : public CActorSmallman
{
public:
    /** @brief 0x14023B4D0 (read). */
    CActorSmallmanMagic(void);

    /** @brief 331: 0x14023BF80 (read), but for the effect of what it throws. */
    bool GetAttackHits(CAttacker::Hits& Hits, MotionNumber Motion, float Frame) const override;

    /** @brief 332: 0x14022E520 (run in an emulator). */
    bool GetAttackTrails(CAttacker::Trails& Trails, MotionNumber Motion) const override;
    const char* GetOwnMotionName(MotionNumber Number) const noexcept override;

    void StartBattle(CStateMachine<CActorVehicle>& Wishes) override;
};
