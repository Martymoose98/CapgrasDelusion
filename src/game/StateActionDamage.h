#pragma once

#include <cstdint>
#include <string>

#include "game/CActor.h"
#include "game/StateActionBase.h"

namespace snow
{

/** @brief What a hit does to the player's body. Retail's numbers, of slot 464 (0x1406B6E40); the names are ours. */
enum class Reeling : int32_t
{
    None = 0,
    Light = 1,
    Middle = 2,
    Heavy = 3,
    Thrown = 4,
    ThrownFar = 5,
    GuardHeld = 6,
    GuardBroken = 7,
    JustGuard = 8,
    Dead = 9,
};

/** @brief What the state has to know of the hit. */
struct Blow
{
    Reeling m_Reeling = Reeling::None;
    uint32_t m_Flags = 0; // DamageFlag
    float m_ThrowForce = 1.0f;
    bool m_bGuardEmpty = false;
    tp::K_MATH::CVector m_Push; // away from the attacker
    CActor::Handle m_Attacker;
};

/**
 * @brief The player reels, is thrown over, gets up again, or dies. Class name from RTTI (vtable 0x140C8CFC8). Motions, sounds, shakes of
 * the camera and the time without hits are all in the actions, whose names are put together here: "damage_reel_s_l". Not built: the other
 * names of a hit that leaves the player in peril (0x14069F3A0), and the camera that turns to whoever has thrown over the player
 * (0x140546510).
 */
class StateActionDamage final : public StateActionBase
{
public:
    StateActionDamage(ActorActionBody& Actor, const Blow& Hit) noexcept : StateActionBase(Actor), m_Hit(Hit) {}

    /** @brief 4: 0x14058BBB0 (read). */
    void OnStart(void) override;

    /** @brief 7: 0x14058C780 (read). */
    bool Update(float Seconds) override;

    /** @brief Whether it cannot get up any more. +0x119. */
    bool IsDead(void) const noexcept { return m_bDead; }

    /** @brief Whether it lies on the ground after a fall. +0x110, which 0x14058A220 sets with these three (read). */
    bool IsDown(void) const noexcept { return m_Step == Step::Down || m_Step == Step::FlungDown || m_Step == Step::Clash; }

private:
    /** @brief Retail's numbers, +0x400 of the controller. */
    enum class Step : int32_t
    {
        Reel = 0,
        Thrown = 1,
        Caught = 2, // it catches itself in the air: the player has asked for it
        CaughtLand = 3,
        Down = 4,
        DownCaught = 5, // it rolls over and gets up at once
        StandUp = 6,
        Flung = 7, // the same once more for ThrownFar
        FlungCaught = 8,
        FlungDown = 9,
        FlungDownCaught = 10,
        FlungStandUp = 11,
        Clash = 12, // against a wall, or somebody else
        ClashStandUp = 13,
        GuardHit = 14,
        GuardBreak = 15,
        Dead = 16,
    };

    /** @brief 0x14058A220 (read). */
    void Begin(Step New);

    /** @brief What it does is in the files as "damage_..." and "dead_...", with the side at the end. */
    std::string MakeName(const char* What, int32_t Side) const;
    void BeginReel(void);
    void BeginThrow(const char* What, float RiseSpeed);
    void BeginGuard(void);

    /** @brief The same action for the air, if there is one and it is in the air. */
    void PlayInAir(const std::string& Name);

    /** @brief The body turns so that it looks at the attacker or right away from them. 0x14058A020 (read). */
    void TurnAlongPush(void);

    void Fly(float Seconds);

    /**
     * @brief 0x14058B800, 0x14058B940 and 0x14058BAD0 (read).
     * @param From the flag of the action from which on it may
     * @param Until the one that ends that
     */
    bool CatchesItself(uint8_t From, uint8_t Until);

    /** @brief Whether it is stopped in its flight by a wall. In 0x14058C4D0 (read), but for actors other than the attacker. */
    bool HasClashed(void) const noexcept;

    Blow m_Hit;
    Step m_Step = Step::Reel;
    int32_t m_Side = 0;        // +0x100, whence the hit came: 0 front, 1 back, 2 left, 3 right
    int32_t m_FrontOrBack = 0; // +0x104
    int32_t m_LeftOrRight = 0; // +0x108
    float m_FlySpeed = 0.0f;   // +0x10C, metres in a frame
    bool m_bDead = false;
    bool m_bHasJustBegun = true; // +0xFC
};

} // namespace snow
