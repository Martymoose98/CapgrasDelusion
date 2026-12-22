#pragma once

#include "game/CActorModelBase.h"

namespace snow
{

struct PlayerSeed;

/**
 * @brief The actor that is played: Nier at any age, or Kaine. Class name from RTTI (vtable 0x140C92E68, 507 functions), where it comes
 * from CActorModelBase by way of CActorBodyBase, ActorActionModel and ActorActionBody. Built so far: it is there, stands on the floor and
 * breathes.
 */
class ActorPlayable final : public CActorModelBase
{
public:
    /** @brief 0x1406AE9C0 (read in parts). */
    ActorPlayable(void);

    /** @brief 499: what the seed says beside the model. */
    void SetSeed(const PlayerSeed& Seed);

    /** @brief 13 and 14: the walls for those whom the computer moves are not in the player's way. 0x14066FDC0, 0x1401BB660 (read). */
    uint32_t GetWallGroups(void) const noexcept override;
    uint32_t GetCeilingGroups(void) const noexcept override;
};

} // namespace snow
