#pragma once

#include "game/PlayerInput.h"
#include "game/StateActionSequential.h"

namespace snow
{

/** @brief Where the stick was, and where it has been thrown to. As the player holds it, not in the world. */
struct StickThrow
{
    StickInput m_From;
    StickInput m_To;
};

/**
 * @brief Turning round on the run: a motion that brings the body to a stop and round, while the actor itself turns in a given number of
 * frames. Class name from RTTI (vtable 0x140C8E090).
 */
class StateActionTurn : public StateActionSequential
{
public:
    StateActionTurn(ActorActionBody& Actor, std::string Name, const StickThrow& Throw)
        : StateActionSequential(Actor, std::move(Name)), m_Throw(Throw)
    {}

    /** @brief 0x14059CFD0 (read). It goes on for a moment where the stick was. */
    void OnStart(void) override;

protected:
    /** @brief 0x14059C970 (read). */
    void UpdatePart(float Seconds) override;

private:
    StickThrow m_Throw;     // +0xF0 and +0xF8
    float m_Yaw = 0.0f;     // +0x100, to where it turns
    float m_Seconds = 0.0f; // +0x104, for how long it has turned
};

/** @brief Class name from RTTI (vtable 0x140C8E158). */
class StateActionRunTurn final : public StateActionTurn
{
public:
    StateActionRunTurn(ActorActionBody& Actor, const StickThrow& Throw) : StateActionTurn(Actor, "run_turn", Throw) {}

    /** @brief 0x14059CF60 and 0x14059CEE0 (read): it runs on. */
    void OnStart(void) override;
    void OnEnd(void) override;
};

/** @brief Class name from RTTI (vtable 0x140C8E228). */
class StateActionDashTurn final : public StateActionTurn
{
public:
    StateActionDashTurn(ActorActionBody& Actor, const StickThrow& Throw) : StateActionTurn(Actor, "dash_turn", Throw) {}

    /** @brief 0x14059CEF0 and 0x14059CEC0 (read): it dashes on. */
    void OnStart(void) override;
    void OnEnd(void) override;
};

} // namespace snow
