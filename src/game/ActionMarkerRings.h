#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "game/ActionMarkers.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"

/**
 * @brief The rings round the marks of ActionMarkers: a clock whose hand goes round once until the time is over, and twelve letters of
 * which one after the other breaks. In retail there are six widgets for it (battle_ca_gauge_widget, 0x1404336F0 and 0x140434660, read);
 * the name is ours. Not built: those of the digital world and of a boss that is a ball.
 */
class ActionMarkerRings
{
public:
    static ActionMarkerRings& GetInstance(void);

    /** @param Battle has to stay */
    void SetFiles(const tp::res::ResourcePack& Battle) noexcept { m_pPack = &Battle; }
    void Finalize(void) noexcept;

    void Update(float Seconds);

    std::vector<const tp::tanda::CompositionNode*> GetRoots(void) const;

    static constexpr int32_t kLetters = 12;

    /** @brief How many of the letters are broken: each stands for a twelfth of the life. In 0x1400B5250 (read). */
    static int32_t CountBroken(int32_t Life, int32_t MaxLife) noexcept;

    /** @brief A place of the world as the windows measure the picture, or none behind the camera. 0x1406DC4F0 (read at its callers). */
    static std::optional<tp::tanda::Vector2> FindOnCanvas(const tp::K_MATH::CVector& Where) noexcept;

private:
    struct Ring
    {
        std::unique_ptr<tp::tanda::CompositionNode> m_Root;
        tp::tanda::CompositionNode* m_pGroup = nullptr; // the one of the four sizes that is seen
        tp::tanda::CompositionNode* m_pClock = nullptr;
        std::array<tp::tanda::CompositionNode*, kLetters> m_Letters = {};
        int32_t m_Broken = 0;
        float m_Opacity = 1.0f; // +0x148
    };

    Ring Open(ActionMarker::Size Size) const;

    /** @brief On the screen where the mark is, and fainter as long as it hides the player. */
    static void Place(Ring& Which, const tp::K_MATH::CVector& Where, float Seconds);

    const tp::res::ResourcePack* m_pPack = nullptr;
    std::vector<Ring> m_Rings;
};
