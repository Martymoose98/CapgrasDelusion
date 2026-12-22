#pragma once

#include "game/StateActionBase.h"

namespace snow
{

/**
 * @brief The player stands and holds a magic that charges: a motion of its own, and others while the body turns. Class name from RTTI
 * (vtable 0x140C8E2F8). Moving, letting go and everything else that is not a jump ends it.
 */
class StateActionMagicCharge final : public StateActionBase
{
public:
    StateActionMagicCharge(ActorActionBody& Actor, Wish Which) noexcept : StateActionBase(Actor), m_Which(Which) {}

    /** @brief 0x1405969D0 (read). */
    void OnStart(void) override;

    /** @brief 0x140596AA0 (read). */
    bool Update(float Seconds) override;

    /** @brief 0x140596A80 (read). */
    void HandleFlag(uint8_t Flag) override;

private:
    /** @brief +0x1C. */
    enum class Pose : int32_t
    {
        Begin = 0,
        Stay = 1,
        TurnLeft = 2,
        TurnRight = 3,
    };

    void Play(Pose Next); // 0x140596870 (read)

    Wish m_Which;            // +0x18
    Pose m_Pose = Pose::Begin;
    bool m_bMayTurn = false; // +0x20
};

} // namespace snow
