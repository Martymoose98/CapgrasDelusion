#pragma once

#include "game/CActor.h"
#include "game/PlaceMover.h"
#include "game/StateActionBase.h"

class CActorBox;

namespace snow
{

class ActorPlayable;

/**
 * @brief The player has hold of a block, as long as the button is down, and pushes or pulls it with the stick, a metre at a time. Class
 * name from RTTI (vtable 0x140C94060). Not built: that enemies nearby turn to the block (0x140588B80).
 */
class StateActionBoxMove final : public StateActionBase
{
public:
    /** @param Stand where the player has to stand for it: CActorBox::FindStand */
    StateActionBoxMove(ActorPlayable& Player, const CActorBox& Box, const tp::K_MATH::CMatrix& Stand) noexcept;

    bool HasHands(void) const noexcept override { return true; }

    /** @brief A script's: nothing hurts who moves a block. 0x14435AF42, _SetPlayerNoDamageInBoxMove (read). */
    static void SetKeepsFromHits(bool Value) noexcept { s_bKeepsFromHits = Value; }

    /** @brief 4 and 5: 0x140589580 and 0x140589280 (read). */
    void OnStart(void) override;
    void OnEnd(void) override;

    /** @brief 7: 0x140589810 (read). */
    bool Update(float Seconds) override;

    /** @brief 10: 0x140589390 (read): the block goes where the motion of the player has a bone for it. */
    void LastUpdate(float Seconds) override;

    /** @brief 12: 0x140589750 (read). */
    void HandleFlag(uint8_t Flag) override;

private:
    /** @brief The numbers are retail's: +0x54. */
    enum class Step : int32_t
    {
        TakesHold = 0,
        Holds = 1,
        LetsGo = 2,
        BeginsToPush = 3,
        Pushes = 4,
        EndsPush = 5,
        BeginsToPull = 6,
        Pulls = 7,
        EndsPull = 8,
    };

    enum class Wants : uint8_t
    {
        Push,
        Pull,
        Nothing,
    };

    /** @brief 0x140588E80 (read). */
    void Begin(Step New);

    /** @brief A metre more, if the block can go there; both then end where they should. 0x140588950 (read). */
    bool BeginMetre(bool IsPushed, bool IsFirst);

    /** @brief What the hands want: nothing if the button is up or the stick at rest. */
    Wants ReadHands(void) const noexcept;

    CActorBox* FindBox(void) const noexcept;

    static inline bool s_bKeepsFromHits = false;

    ActorPlayable& m_Player;
    CActor::Handle m_Box;            // +0x18
    tp::K_MATH::CMatrix m_Stand;     // +0x24
    PlaceMover m_Mover;              // +0x60
    Step m_Step = Step::TakesHold;
    tp::K_MATH::CVector m_PlayerEnd; // +0x11C
    tp::K_MATH::CVector m_BoxEnd;    // +0x138
    bool m_bBoxGoesAlong = false;    // +0x128
};

} // namespace snow
