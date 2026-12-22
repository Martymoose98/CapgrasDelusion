#pragma once

#include <cstdint>
#include <optional>

#include "game/ActorActionBody.h"
#include "game/PlayerInput.h"
#include "game/ScriptAction.h"

namespace snow
{

struct PlayerSeed;

/** @brief Retail's bits for what the player may not do. The names are ours. */
enum Forbidden : uint32_t
{
    Forbidden_Move = 0x1,
    Forbidden_Jump = 0x2,
    Forbidden_Attack = 0x4, // nobody asks for it yet
    Forbidden_Run = 0x2000,
    Forbidden_Dash = 0x4000,
    Forbidden_SecondJump = 0x8000,
};

/**
 * @brief The actor that is played: Nier at any age, or Kaine. Class name from RTTI (vtable 0x140C92E68, 507 functions). Built so far: it
 * stands, walks, runs, dashes, jumps and falls, by the stick and one button, does what scripts say, and goes under in deep water.
 */
class ActorPlayable final : public ActorActionBody
{
public:
    /** @brief 0x1406AE9C0 (read in parts). */
    ActorPlayable(void);

    /** @brief 499: what the seed says beside the model. 0x1406CC840 (read in parts). */
    void SetSeed(const PlayerSeed& Seed);

    /** @brief 501: the devices as this frame sees them. 0x1406C9750 and 0x1406BCB40 (read), but for what scripts and menus hold back. */
    void SetInput(const PlayerInput& Input) noexcept { m_Input = Input; }

    void PrepareExecute(float Seconds) override;

    /** @brief 43: others have to go round it. 0x1406BE720 (read), but for moments in which nobody can touch it. */
    bool IsSolid(void) const noexcept override { return CollidesWithLevel(); }

    bool IsJumpPressed(void) const noexcept override { return m_Hands.m_bJumpPressed; }
    uint8_t GetPlayerNumber(void) const noexcept override { return m_PlayerNumber; }

    // For scripts, talks and scenes.

    /**
     * @brief A script takes over and makes it do something; what it does last goes on until EndScriptMode. Asked for while it still looks
     * round, the next action waits until it has. 0x1406CC460 (read).
     */
    void DoForScript(ScriptAction Action);

    /** @brief The hands count again. _EndUniqueActorScriptMode, 0x1406E8BC0 (read at its command). */
    void EndScriptMode(void) noexcept;

    bool IsLedByScript(void) const noexcept { return m_ScriptAction.m_Kind != ScriptAction::Kind::None; }

    /** @brief For the next DoForScript, and only for that one: +0x6B910, +0x6B914 and +0x6B918. */
    void SetNextScriptSpeedMode(int32_t Mode) noexcept { m_NextSpeedMode = Mode; }
    void SetNextScriptArrival(ScriptAction::Arrival Arrival) noexcept { m_NextArrival = Arrival; }
    void SetNextScriptIgnored(float MetresOrDegrees) noexcept { m_NextIgnored = MetresOrDegrees; }

    /** @brief Whether the devices count for the player: not while a script leads it or the game is paused. 0x1406BCB40 (read). */
    bool AreHandsFree(void) const noexcept;

    /** @brief What it may not do, a bit each of Forbidden: in this frame, or until a script allows it again (+0x6B754, +0x6B75C). */
    void Forbid(uint32_t Actions) noexcept { m_ForbiddenNow |= Actions; }
    void SetForbiddenByScript(uint32_t Actions, bool IsForbidden) noexcept;
    bool IsForbidden(uint32_t Actions) const noexcept { return (m_ForbiddenNow & Actions) != 0; }

    /** @brief _SetPlayerForceNoMove, 0x1406FF6B0: it stays where it is, whatever it does. +0x5FE1A; that its way is dropped is inferred. */
    void SetForcedToStay(bool Value) noexcept { m_bIsForcedToStay = Value; }

    // For StateActionEvent.
    ScriptAction& GetScriptAction(void) noexcept { return m_ScriptAction; }
    bool TakeNextScriptAction(void);
    void FinishScriptAction(void);

    std::optional<int32_t> GetScriptSpeedMode(void) const noexcept override;

    // 380 to 385: 0x1406B6060, 0x1406B60A0, 0x1406B6040, 0x1406B5FF0 and 0x1406B5FA0 (read), but for riding.
    bool CanMove(void) const noexcept override { return !IsForbidden(Forbidden_Move); }
    bool CanRun(void) const noexcept override { return !IsForbidden(Forbidden_Run); }
    bool CanDash(void) const noexcept override { return !IsForbidden(Forbidden_Dash) && ActorActionBody::CanDash(); }
    bool CanJump(void) const noexcept override { return !IsForbidden(Forbidden_Jump) && ActorActionBody::CanJump(); }
    bool CanJumpAgain(void) const noexcept override;

    void UpdateModel(float Seconds) override;

    // 391 to 399, for hands that carry nothing: 0x1406BA1A0, 0x1406BA780, 0x1406B9F80, 0x1406B9320, 0x1406BA3A0, 0x1406B99C0, 0x1406B9500,
    // 0x1406B9710 and 0x1406B9CB0 (read).
    std::string GetStandAction(void) const override;
    std::string GetWalkAction(int32_t Side, bool Begins) const override;
    std::string GetRunAction(int32_t Side, bool Begins) const override;
    std::string GetDashAction(int32_t Side, bool Begins) const override;
    std::string GetBrakeAction(int32_t Side) const override;
    std::string GetJumpAction(MoveKind From, bool Begins) const override;
    std::string GetSecondJumpAction(MoveKind From) const override;
    std::string GetFallAction(MoveKind From) const override;
    std::string GetLandAction(MoveKind From, int32_t Side, bool GoesOn) const override;

protected:
    /** @brief 59: 0x1406BB580, metres. */
    float GetDeadlyFall(void) const noexcept override;

    /** @brief 176 and 178: 0x1406CB040 and 0x1406CB0E0 with 0x1406CB9D0 (read). */
    void OnDeadlyFall(void) override;
    void OnDeadlyGround(const CollisionHit& Ground) override;

private:
    /** @brief How the names of actions begin: of those that dash, and of those in the air. */
    std::string GetDash(void) const;
    std::string GetStart(MoveKind From) const;

    PlayerInput m_Input;                         // +0x15CE8 and on
    PlayerInput m_Hands;                         // of these what counts in this frame
    ScriptAction m_ScriptAction;                 // +0x6B784
    std::optional<ScriptAction> m_WaitingAction; // +0x6B840
    int32_t m_NextSpeedMode = 0;                 // +0x6B910
    ScriptAction::Arrival m_NextArrival = ScriptAction::Arrival::OnTheSpot;
    float m_NextIgnored = -1.0f;
    uint32_t m_ForbiddenNow = 0;      // +0x6B754
    uint32_t m_ForbiddenByScript = 0; // +0x6B75C
    float m_NoJumpSeconds = 0.0f;     // +0x6B954
    bool m_bIsForcedToStay = false;   // +0x5FE1A
    uint8_t m_PlayerNumber = 0;       // PlayerSeed::m_Number
};

} // namespace snow
