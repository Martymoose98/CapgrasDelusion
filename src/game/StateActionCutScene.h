#pragma once

#include "game/StateActionBase.h"

namespace snow
{

/**
 * @brief The player acts in a scene and decides nothing: the scene says what they do and where they are, until 0x1406CBC10 lets go of them.
 * Class name from RTTI (vtable 0x140C94BD0, over StateActionSpecial). Not built: magic is put away meanwhile (0x140549330).
 */
class StateActionCutScene final : public StateActionBase
{
public:
    explicit StateActionCutScene(ActorActionBody& Actor) noexcept : StateActionBase(Actor) {}

    /** @brief 0x140581D70 (read): the actions before give way, and the body is this state's own. */
    void OnStart(void) override;

    /** @brief 0x140580B00 (read in parts). */
    void OnEnd(void) override;

    /** @brief 0x1405851E0 (read): it is never over by itself. */
    bool Update(float) override { return false; }
};

} // namespace snow
