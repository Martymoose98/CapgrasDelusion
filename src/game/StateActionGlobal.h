#pragma once

#include <string>

#include "game/ActionStateController.h"

namespace snow
{

class ActorActionBody;

/**
 * @brief Standing, walking, running, dashing, jumping, falling and landing: which it is now, and the action for it. It goes on beside the
 * state that is on, and while that one plays the motions itself, only in numbers. Class name from RTTI.
 */
class StateActionGlobal
{
public:
    explicit StateActionGlobal(ActorActionBody& Actor) noexcept : m_Actor(Actor) {}

    StateActionGlobal(const StateActionGlobal&) = delete;
    StateActionGlobal& operator=(const StateActionGlobal&) = delete;

    /** @brief 7: 0x1406A1EC0 (read). */
    void Update(float Seconds);

private:
    // Each begins a mode. Anew: even if it goes on already. 0x1406A1080, 0x1406A1370, 0x1406A0EB0, 0x1406A0140, 0x1406A1210, 0x1406A0780,
    // 0x1406A0370, 0x1406A0580 and 0x1406A09A0 (read).
    void StartStand(bool Anew);
    void StartWalk(int32_t Side, bool Anew, bool Begins);
    void StartRun(int32_t Side, bool Anew, bool Begins);
    void StartDash(int32_t Side, bool Anew, bool Begins, float Seconds);
    void StartBrake(bool Anew);
    void StartJump(bool Begins, bool Anew);
    void StartSecondJump(bool Jumps);
    void StartFall(bool Anew);
    void StartLand(bool Anew);

    /** @brief Walking, running or dashing. 0x1406A0D30 (read). */
    void StartMove(int32_t Side, bool Begins, float Seconds);

    /** @brief After a state the mode's action begins again. In 0x1406A1EC0. */
    void BeginAgain(float Seconds);

    /** @brief The button and the moment the feet leave the ground. True when a jump has begun. 0x14069FEE0 (read). */
    bool UpdateJump(void);

    /** @brief On the ground: what the stick asks for. 0x1406A1640 (read). */
    void UpdateMode(float Seconds);
    void StopMoving(bool MayBrake, float KindTime);

    /** @brief Whether braking or landing may be cut short now. */
    bool MayLeave(MoveMode Mode, bool MayGoOn);
    void UpdateDashInAir(float Seconds) noexcept;

    void SetMode(MoveMode Mode) noexcept;
    void Play(const std::string& Name);

    /** @brief Whether the action of the mode, or one of that name, goes on. While a state has the body, none does. */
    bool IsPlaying(const char* Name = nullptr) const noexcept;
    bool HasBody(void) const noexcept;

    /** @brief What it was doing on the ground, for the names of what it does in the air. */
    MoveKind GetGroundKind(void) const noexcept;

    /** @brief How far a dash is. +0x1C of retail's. */
    enum class DashPart : int32_t
    {
        None = 0,
        Begins = 1,
        GoesOn = 2,
    };

    ActorActionBody& m_Actor;
    BodyUse m_LastBodyUse = BodyUse::Mode; // +0x18 of retail's
    DashPart m_DashPart = DashPart::None;  // +0x1C
    bool m_bKeepsJump = false;             // +0x20
};

} // namespace snow
