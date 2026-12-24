#pragma once

#include <cstdint>

#include "game/CActorVehicle.h"
#include "game/CStateMachine.h"

/**
 * @brief The motions of the giants with one eye by their numbers, which are others than those of who has two legs: a list of 36, out of
 * what the program fills when it starts (0x140005AA0, measured). Not asked for by what is built: 5 (a turn by half a circle), 12 to 19,
 * those of blows that only the larger ones have, and 20 and 23 to 31, for pieces of armour that break.
 */
enum class GiantMotion : int32_t
{
    Stand = 0,
    Roar = 1,
    Walk = 2,
    RotateLeft = 3,
    RotateRight = 4,
    SwingRight = 6,      // the right hand comes round,
    SlamLeft = 7,        // the left one down on the ground,
    BackSwingRight = 8,  // the right one back,
    SlamBoth_maybe = 9,
    SwingLeft = 10,
    BackSwingLeft = 11,
    ShakenRight = 21,    // by a guard just in time
    ShakenLeft = 22,
    Fall = 32,
    Lie = 33,
    Rise = 34,
    Die = 35,
    Count = 36,
};

/** @brief CActorVehicle keeps the numbers of all kinds under one name. */
constexpr CActorVehicle::MotionNumber ToNumber(GiantMotion Which) noexcept
{
    return static_cast<CActorVehicle::MotionNumber>(Which);
}

/**
 * @brief Who is so large that hits meet the collision of the model instead of a ball. Class name from RTTI; the classes below it are
 * CActorGiantCycrops, CActorBeamCycrops and the two in armour. Their states are templates with the class in retail.
 */
class CActorGiant : public CActorVehicle
{
public:
    static constexpr int32_t kHeadPart = 40; // the numbered place of the model

    /** @brief 18, 98 and 99 (measured in the vtables): walls do not shield it, and it has a body. */
    bool IsShieldedByWalls(void) const noexcept override { return false; }
    int32_t GetBodyNumber(void) const noexcept override { return kBody; }

    /** @brief 85 and 87: one, on its back. 0x1401A7500 and 0x1401B8700 (read). */
    int32_t GetAimPointCount(void) const noexcept override { return IsShown() ? 1 : 0; }
    tp::K_MATH::CVector GetAimPoint(int32_t Point) const noexcept override;

    /** @brief 70: whom enemies strike. */
    uint32_t GetTargets(void) const noexcept override { return Kind_Player | Kind_Companion | Kind_Unknown10 | Kind_Unknown800; }

    /** @brief 340: 0x1401B87F0 (read). */
    bool IsDown(void) const noexcept override;

    /** @brief 180: 0x1401B8900 with 0x140199A50 (read), of their messages those of marks and the one for a blow that was turned back. */
    int32_t HandleMessage(const ActorMessage& Message) override;

    /** @brief 372: 0x1401BB6A0 (read). */
    bool HandleStateMessage(const StateMessage& Message) override { return m_Wishes.HandleMessage(Message); }

    /** @brief 157 and 158: 0x1401BD120 and 0x1401BD780 (read): first what it wants, then how it moves. */
    bool ExecuteFourth(float Seconds) override;
    void UpdateModel(float Seconds) override;

    /** @brief 387: 0x1401B85E0 (read): it bleeds, and cries out now and then. */
    void Suffer(const DamageResult& Result) const;

protected:
    static constexpr int32_t kBody = 0x100;

    /** @brief 0x1401B8820 (read). */
    CActorGiant(void);

    CStateMachine<CActorVehicle>& GetWishes(void) noexcept { return m_Wishes; }

private:
    CStateMachine<CActorVehicle> m_Wishes; // +0x16A58 of CActorGiantCycrops
};

/**
 * @brief The giant with one eye (models GMC010 and GMC020). Class name from RTTI (vtable 0x140B1D970), 25 functions of its own and nine
 * states for its battle. It comes nearer, strikes with both hands and one after the other, throws something from afar and roars; hits hurt
 * it, but it does not flinch, and at the end it lies there with a mark on it. Not built: the armour of GMC020 and what depends on it, the
 * turn by half a circle, and how a script leads it.
 */
class CActorGiantCycrops final : public CActorGiant
{
public:
    /** @brief 0x1401B9DB0 (read). */
    CActorGiantCycrops(void);

    /** @brief 162: 0x1401BBD10 (read). */
    void Begin(void) override;

    const char* GetOwnMotionName(MotionNumber Number) const noexcept override;

    /** @brief 82 to 84: 0x1401BB660, 0x14016DF80 and 0x1401BB5B0 (read): places all over it, by chance, at which bullets can aim. */
    int32_t GetHitBallCount(void) const noexcept override { return IsShown() ? kBallCount : 0; }
    float GetHitBallRadius(int32_t Ball) const noexcept override;
    tp::K_MATH::CVector GetHitBallCenter(int32_t Ball) const noexcept override;

    /** @brief Its last life is a mark that the player has to break (CStateActionMarker_Giant). As long as this is so no hit costs any. */
    void SetMarked(bool Value) noexcept { m_bIsMarked = Value; }

    /** @brief What the player has done to such a mark, which counts for the next one, too. +0x150D4. */
    int32_t GetMarkDamage(void) const noexcept { return m_MarkDamage; }

    int32_t HandleMessage(const ActorMessage& Message) override;

    /** @brief 331: 0x1401BA950 (run in an emulator for each eighth of a frame, but for the two directions by chance, which are read). */
    bool GetAttackHits(CAttacker::Hits& Hits, MotionNumber Motion, float Frame) const override;

    /** @brief 332: 0x1401BB480 (run in an emulator). */
    bool GetAttackTrails(CAttacker::Trails& Trails, MotionNumber Motion) const override;

protected:
    /** @brief 171: 0x1401BCF50 (read), but for the armour of the larger one. */
    bool TakeHit(DamageInfo& Hit, DamageResult& Result, int32_t Ball) override;

private:
    static constexpr int32_t kBallCount = 6;

    /** @brief A hit with its own strength, at a place of its model. */
    EnemyHit MakeHit(int32_t Part, float Radius, const tp::K_MATH::CVector& Offset) const;

    bool GetSwingHits(CAttacker::Hits& Hits, bool IsRight, float Frame) const;
    bool GetBackSwingHits(CAttacker::Hits& Hits, bool IsRight, float Frame) const;

    bool m_bIsMarked = false; // +0x150D0 and +0x150D1
    int32_t m_MarkDamage = 0; // +0x150D4
};
