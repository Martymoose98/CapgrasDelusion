#pragma once

#include <memory>

#include "game/CActor.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"

/**
 * @brief What marks whom the player aims at: a small sign on the best target of a fight, with a ring that flashes when it is another one,
 * and four arrows round one that is locked on to.
 * TargetMarkerWidgetBase and NormalTargetMarkerWidget (0x1404454F0, 0x1404452D0, 0x1404455C0 and 0x140445AA0, read). Not built: the
 * other look of it in the digital world.
 */
class TargetMarker
{
public:
    static TargetMarker& GetInstance(void);

    /** @param Battle has to stay */
    void SetFiles(const tp::res::ResourcePack& Battle);
    void Finalize(void) noexcept;

    /** @brief 0x140445AA0 (read). */
    void Update(float Seconds);

    /** @brief _SetTargetMarkerVisibleFlag, 0x140458A10 (read). +0x80. The end of a map shows them again (inferred). */
    void SetShown(bool Value) noexcept { m_bIsShown = Value; }

    const tp::tanda::CompositionNode* GetRoot(void) const noexcept { return m_Root.get(); }

    /**
     * @brief What is left of the way from one target to the next after one more step; at 60 pictures a second it is retail's own, which
     * takes the share off the rest in every picture. In 0x140445AA0 (read).
     */
    static float GetWayLeft(float MovedSeconds, float Seconds) noexcept;

private:
    /** @brief Opens or closes the one of the two that counts now. 0x1404455C0 (read). */
    void SetOpen(bool IsOpen);

    /** @brief Nobody aims at anything any more. */
    void Close(void);

    /** @brief The small one is only for those who have drawn their weapon, or cast magic, in this fight. In 0x1404455C0 (read). */
    bool HasAimed(void);

    /** @brief Where the rings are now, on their way to the target. */
    tp::tanda::Vector2 MoveTo(const tp::tanda::Vector2& Goal, float Seconds);

    std::unique_ptr<tp::tanda::CompositionNode> m_Root;
    tp::tanda::CompositionNode* m_pAim = nullptr;  // +0xA0, "target_marker_circle"
    tp::tanda::CompositionNode* m_pLock = nullptr; // +0xA4, in the file "target_lock_circle"
    CActor::Handle m_Target;                       // +0x84
    tp::tanda::Vector2 m_Place;                    // +0x98
    float m_MovedSeconds = 0.0f;                   // +0x94
    bool m_bIsShown = true;                        // +0x80
    bool m_bHasAimed = false;                      // +0x81
    bool m_bIsLocked = false;                      // +0x82
    bool m_bHadTarget = false;                     // +0x83
    bool m_bIsMoving = false;                      // +0x8C
};
