#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "game/CActorModelBase.h"
#include "game/CAudioMan.h"

namespace snow
{

class ActorPlayable;

} // namespace snow

/**
 * @brief A block that the player takes hold of from any of its four sides, and pushes and pulls metre by metre. Class name from RTTI
 * (vtable 0x140B00150). Not built: the one that goes only so far (+0x14E44), and its own collision that is a little wider than its model.
 */
class CActorBox final : public CActorModelBase
{
public:
    /** @brief 0x14018D140, with 162 and 0x140164EC0 (read). */
    CActorBox(void);

    /** @brief How large it is, by the name of its model, which has to be there; and the player can use it. 261: 0x140165E90 (read). */
    void Prepare(std::string_view ModelName);

    float GetHalfEdge(void) const noexcept { return m_HalfEdge; }

    /** @brief 101: 0x140162060 (read), but for the shelves, which have it at one end. */
    tp::K_MATH::CVector GetMarkerPlace(void) const noexcept override
    {
        return GetPosition() + tp::K_MATH::CVector{ 0.0f, m_MarkerHeight, 0.0f };
    }

    /** @brief 47: the collision of its model is in the way, and no ball round it. */
    bool KeepsOthersOut(void) const noexcept override { return false; }

    /**
     * @brief Where the player stands to take hold of it, if they can: on the same floor, with nothing in between and ground to stand on.
     * 0x1406BEB60 with 0x1406BF200 (read).
     */
    std::optional<tp::K_MATH::CMatrix> FindStand(const snow::ActorPlayable& Player) const;

    /**
     * @brief Whether it can go one metre on: it needs a motion for that, and no wall in the way of it or of the player. Then its motion
     * begins. Message 21 in 0x140166E80 (read).
     * @param IsFirst of several steps, which have a motion of their own
     */
    bool BeginStep(const snow::ActorPlayable& Player, bool IsPushed, bool IsFirst);

    /** @brief The player holds it, or lets it go: messages 19 and 18 in 0x140166E80 with 0x140169AA0 (read). The script hears of both. */
    void SetHeld(bool IsHeld);

    /** @brief The sound of its way over the ground: messages 54 and 55 in 0x140166E80 (read). */
    void SetScraping(bool IsScraping);

    /** @brief 180: the player has pressed the button at it. */
    int32_t HandleMessage(const ActorMessage& Message) override;

    /** @brief 181: 0x140168E30 (read), from scripts: whether it can be used, or that it never can be again. */
    int32_t HandleScriptMessage(int32_t Number, int32_t Value) override;

    /** @brief 156: 0x140163750 (read): its motion is over, and when the camera is outside of it, it is in the way again. */
    void PrepareExecute(float Seconds) override;

private:
    /** @brief 0x140162550 (read): some are of wood. */
    uint32_t GetSound(uint32_t Usual) const noexcept { return Usual + (m_bIsWooden ? 1 : 0); }

    /** @brief 0x140169950 (read). */
    void SetUsable(bool IsUsable);

    void TellScript(const char* pFunction) const;

    float m_HalfEdge = 0.5f;       // +0x14B4
    float m_MarkerHeight = 0.0f;
    float m_LeastFacing = 0.0f;
    bool m_bIsWooden = false;
    bool m_bIsLocked = false;      // 99 at +0x14E44
    bool m_bWaitsForCamera = false; // +0x15070
    SoundHandle m_Scraping;
};
