#pragma once

#include <memory>

#include "game/AreaPicture.h"
#include "game/UiFont.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"

/**
 * @brief The small map in the corner: the place's picture goes by under the player, and signs say who is where. A part of the object at
 * +0x98 of 0x14007DB30's, as are the gauges' neighbours; the name is ours (0x14045ACE2, 0x14045AF20 and 0x140458B40, read). Not built: the
 * look of the digital world.
 */
class MiniMap
{
public:
    static MiniMap& GetInstance(void);

    void SetFiles(const tp::res::ResourcePack& Battle, const tp::res::ResourcePack& Icons, const UiFont& Font) noexcept;
    void Finalize(void) noexcept;

    /** @brief Which map it is, by a level's script; AreaMap::kNone for none. 0x140459860 (read). */
    void SetMap(int32_t Number);
    int32_t GetMap(void) const noexcept { return m_Number; }

    /** @brief Scripts switch it on and off. 0x140457E50 and 0x1404569A0 (read). @param AtOnce without fading */
    void SetOn(bool IsOn, bool AtOnce) noexcept;

    /** @brief At the start of a level nobody has said yet which map it has. 0x140457180 (read). */
    void Clear(void) noexcept;

    void Update(float DeltaSeconds);

    /** @brief Null when there is nothing to see. */
    const tp::tanda::CompositionNode* GetRoot(void) const noexcept;

private:
    MiniMap(void) = default;

    void CreatePicture(const AreaMap& Map);

    /** @brief The sign for where the story goes on; at the edge as long as that is outside of the frame. In 0x140458B40 (read). */
    void UpdateGoal(const AreaMap& Map, const tp::tanda::Vector2& Frame);
    static bool MayShow(void);

    int32_t m_Number = AreaMap::kNone; // +0xA324
    bool m_bIsOn = true;               // +0xA321, there the other way round
    bool m_bShows = false;             // +0xA32A
    bool m_bHasFailed = false;
    const tp::res::ResourcePack* m_pBattle = nullptr;
    const tp::res::ResourcePack* m_pIcons = nullptr;
    const UiFont* m_pFont = nullptr;
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack; // the picture
    std::unique_ptr<tp::tanda::CompositionNode> m_Root;
    tp::tanda::CompositionNode* m_pFrame = nullptr;   // what is seen of the picture
    tp::tanda::CompositionNode* m_pGoal = nullptr;    // the sign for where the story goes on
    AreaPicture m_Picture;
};
