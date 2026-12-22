#pragma once

#include <cstdint>

#include "game/CActor.h"
#include "game/PlaceMover.h"
#include "game/StateActionBase.h"

class CActorDoor;

namespace snow
{

class ActorPlayable;

/**
 * @brief The player's hand at a door: goes to where the motion begins, then the door opens, and the motion takes the player through it.
 * Class name from RTTI (vtable 0x140C944B0), of the kind StateActionSpecial. Not built: the
 * camera of its own that a script can ask for (_ReserveDoorCamera, 0x14010E180); the door of the ship, "door001_mermaid_01_a", whose walls
 * count for the player; and doors behind which a talk begins (+0x6E960 of the player).
 */
class StateActionOpenDoor final : public StateActionBase
{
public:
    /** @brief 0x1406B0030, and message 0x29 in 0x1406C4E60 (read). */
    StateActionOpenDoor(ActorPlayable& Player, const CActorDoor& Door) noexcept;

    bool HasHands(void) const noexcept override { return true; }

    /** @brief 4: 0x140582C60 with 0x1405830D0 (read). */
    void OnStart(void) override;

    /** @brief 5: 0x140580CE0 with 0x140580EC0 (read). */
    void OnEnd(void) override;

    /** @brief 7: 0x140585BD0 (read). */
    bool Update(float Seconds) override;

    /** @brief _SetDoorMotionShort: 0x1406F8BA0 (read). For double doors: whoever is through can walk on before the motion is over. */
    static void SetShort(bool Value) noexcept { s_bShort = Value; }

private:
    enum class Step : int32_t
    {
        Fits = 0,  // 0x24A of retail's, which counts lines of its source
        Opens = 1, // 0x24C
        Goes = 2,  // 0x288
    };

    CActorDoor* FindDoor(void) const noexcept;

    /** @brief 18: 0x1405805A0 (read). False when it is there. */
    bool GoToPlace(float Seconds);
    void BeginToOpen(void);

    /**
     * @brief Up and down with the ground on the way through, for before and behind a door it is not always equally high. Ours: retail leaves the
     * height to the feet that find the ground (inferred), and those are not built.
     */
    void FollowFloor(float Seconds);

    /** @brief 16 and 17: 0x140580760 and 0x1405808E0 (read). */
    void SetInWorld(bool Value) noexcept;

    static bool s_bShort; // 0x14435B010

    ActorPlayable& m_Player;
    PlaceMover m_Mover;          // +0x20
    int32_t m_Leaves;            // +0xE0, one less
    int32_t m_Side;              // +0xE4
    CActor::Handle m_Door;       // +0xE8
    Step m_Step = Step::Fits;    // +0xF0
    tp::K_MATH::CMatrix m_Stand; // +0x114
    bool m_bIsBack = false;      // +0x146, the level counts for it again
};

} // namespace snow
