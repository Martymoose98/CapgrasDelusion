#include "game/ActorPlayable.h"

#include "capgras/Log.h"

namespace snow
{

ActorPlayable::ActorPlayable(void) { SetKind(Kind_Player); }

void ActorPlayable::SetSeed(const PlayerSeed&)
{
    static constexpr const char* kIdle = "NIER013_idle_lp"; // until the table of the actions names it

    tp::mot::MotionOrder Order;
    Order.m_Motion = GetMotion().GetMotions().Find(kIdle);
    Order.m_bLoops = true;

    if (Order.m_Motion == tp::mot::MotionPackages::kNoMotion || !Play(0, Order))
    {
        capgras::Log("the player has no motion %s", kIdle);
    }

    capgras::NotBuilt(0x1406C40A0, "the player's numbers, the book, feet that find the ground");
}

uint32_t ActorPlayable::GetWallGroups(void) const noexcept
{
    return ToMask(CollisionGroup::Floor) | ToMask(CollisionGroup::Wall) | ToMask(CollisionGroup::CharacterWall);
}

uint32_t ActorPlayable::GetCeilingGroups(void) const noexcept
{
    return ToMask(CollisionGroup::Wall) | ToMask(CollisionGroup::CharacterWall);
}

} // namespace snow
