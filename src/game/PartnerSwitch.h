#pragma once

#include <memory>
#include <optional>

#include "game/PlayableManager.h"
#include "game/PlayerInput.h"
#include "game/WayChase.h"
#include "game/WeaponMan.h"
#include "libtp/math/KMath.h"

namespace snow
{

/**
 * @brief Ours, nothing of it is in retail: the hands move Kaine instead of the player for a while, and the player goes along and fights
 * by himself. She is the Kaine of the game's own table of those who can be played, with her actions, her weapon and the numbers that the
 * save has for her. What the story does it does with the player: for a scene, a talk, a door and the end of the map he is back at once,
 * where she was, and she takes over again when it is done with him.
 */
class PartnerSwitch
{
public:
    static PartnerSwitch& GetInstance(void);

    /** @brief The other one, as soon as that is possible; the wish waits for her files, and else for a moment only. */
    void Ask(void) noexcept { m_WishSeconds = kPatience; }

    /** @brief Once in a frame, before anybody acts: loads her as soon as she goes along, and does what was asked for. */
    void Update(float Seconds);

    /** @brief One frame of who goes along, after that of whoever is played. */
    void UpdateBuddy(float Seconds);

    void Draw(void);

    /** @brief For the story: the player is played again, in her place, until it lets go of him. Nothing if he already is. */
    void Return(void);

    bool IsSwitched(void) const noexcept { return m_bIsSwitched; }

    /** @brief The player while she is played, else null. */
    ActorPlayable* GetBuddy(void) const noexcept { return m_bIsSwitched ? m_Other.get() : nullptr; }

    void EndMap(void) noexcept;
    void Finalize(void) noexcept;

private:
    static constexpr float kPatience = 0.5f; // a blow or a jump may still have to end

    PartnerSwitch(void) noexcept : m_Weapons(WeaponMan::kKaineWeapon) {}

    void Load(void);
    bool Prepare(void);
    bool CanLeave(const ActorPlayable& Who) const noexcept;
    void TakeKaine(void);
    void TakePlayer(bool InHerPlace);
    bool AreTogether(const CActor& One, const CActor& Other) const noexcept;
    void GiveLevel(void) const noexcept;

    /** @brief What the hands of who goes along do: to an enemy near by, or after whoever is played. */
    PlayerInput Think(const ActorPlayable& Buddy, float Seconds);
    std::optional<tp::K_MATH::CVector> FindEnemy(const ActorPlayable& Buddy) const;
    void BringBack(ActorPlayable& Buddy) const;

    float m_WishSeconds = 0.0f; // that the wish still counts for
    bool m_bIsSwitched = false;
    bool m_bGoesBack = false;    // the story has interrupted it
    float m_QuietSeconds = 0.0f; // that nothing speaks against it
    PlayableManager::Packs m_Packs;
    WeaponMan m_Weapons;
    std::unique_ptr<ActorPlayable> m_Other; // she, or the player while she is played
    WayChase m_Chase;
    bool m_bFollows = false;
    float m_Seconds = 0.0f; // that they have been switched for
};

} // namespace snow
