#pragma once

#include <optional>

#include "game/CActor.h"
#include "game/StateActionBase.h"

namespace snow
{

class ActorPlayable;

/**
 * @brief The player in a talk: stands, puts the weapon away, and moves their hands while they speak. Class name from RTTI (vtable
 * 0x140C309C0). What they do is in the actions "talk_play" and "talk_stay".
 */
class StateActionTalk final : public StateActionBase
{
public:
    /** @param Partner whom the player speaks with; it decides from which side the gesture is */
    StateActionTalk(ActorPlayable& Player, const CActor::Handle& Partner) noexcept;

    bool HasHands(void) const noexcept override { return true; }

    /** @brief 4: 0x14059BD20 (read). */
    void OnStart(void) override;

    /** @brief 5: 0x14059BCF0 (read). */
    void OnEnd(void) override;

    /** @brief 7: 0x14059BE30 (read). */
    bool Update(float Seconds) override;

    /** @brief 0x14059BCB0 and 0x14059BCD0 (read). @param Waits until what they do now is over */
    void Speak(bool Waits) noexcept { Ask(true, Waits); }
    void Listen(bool Waits) noexcept { Ask(false, Waits); }

    /** @brief The talk is over; what must not be cut short still goes on. +0x108. */
    void Finish(void) noexcept { m_bIsOver = true; }
    void GoOn(void) noexcept { m_bIsOver = false; }
    bool IsOver(void) const noexcept { return m_bIsOver; }

    const CActor::Handle& GetPartner(void) const noexcept { return m_Partner; }

private:
    void Ask(bool Speaks, bool Waits) noexcept;

    /** @brief Whether an action goes on that has asked not to be cut short, as putting the weapon away does. +0x3B4 of the controller. */
    bool MustGoOn(void) const noexcept;
    void Play(bool Speaks);

    ActorPlayable& m_Player;
    CActor::Handle m_Partner;            // +0xD0
    std::optional<bool> m_Wanted;        // +0xFC, 1 to speak and 2 to listen
    std::optional<bool> m_Now;           // +0x100
    bool m_bWaits = false;               // +0x104
    bool m_bIsOver = false;              // +0x108
};

} // namespace snow
