#pragma once

#include <cstdint>

#include "game/MenuParts.h"
#include "game/WeaponSpec.h"

/**
 * @brief The picture of a weapon in a menu: a part that three menus share, with a layer for each kind of weapon. The pictures themselves are
 * among those that every document can use, one for each level at which a weapon looks another way. 0x1404463D0 and 0x140446410 (read). Not
 * built: the information window and the book, which show it too, and one weapon that has another picture for some time (0x140408D60).
 */
class WeaponPicture
{
public:
    static constexpr menu_parts::Part kPart = { "ui/tanda/common/arms_img", "arms_img.tanda", "arms_img" };

    /** @brief Puts the part into its place. False if there is none. */
    bool Create(const tp::tanda::CompositionNode& Owner, const char* Layer, const tp::res::ResourcePack& Pack);
    void Clear(void) noexcept { m_pNode = nullptr; }

    /** @param Level from 0 on. False if the weapon has no picture: then nothing is shown. */
    bool Show(const snow::WeaponSpec& Weapon, int32_t Level);

private:
    tp::tanda::CompositionNode* m_pNode = nullptr;
};
