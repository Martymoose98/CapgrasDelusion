#pragma once

#include <cstdint>
#include <memory>

#include "game/UiFont.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"

/**
 * @brief The sign over the player that says which level they have reached. CLevelUpAnnounce in retail's RTTI (vtable 0x140AD2468), a part
 * of the object at 0x14277E230, with EventLevelUp as its picture.
 */
class LevelUpNotice
{
public:
    static constexpr const char* kPackName = "ui/tanda/event/event_level_up";

    static LevelUpNotice& GetInstance(void);

    void SetFiles(const tp::res::ResourcePack& Pack, const UiFont& Font) noexcept;
    void Finalize(void) noexcept;

    /** @brief 0x1400BEC80 (read). @param Level counted from 0 */
    void Show(int32_t Level);

    /** @brief 0x1400BED80 (read): it goes along with the player, and closes when it has opened. */
    void Update(float DeltaSeconds);

    /** @brief Whether the camera looks down so steeply that such signs behave in another way. 0x14035FAD0 (read), without its other reason,
     * a view from the top. */
    static bool LooksFromAbove(void) noexcept;

    /** @brief At the end of a map. */
    void Close(void) noexcept { m_Root.reset(); }

    /** @brief Null when there is nothing to see. */
    const tp::tanda::CompositionNode* GetRoot(void) const noexcept;

private:
    LevelUpNotice(void) = default;

    const tp::res::ResourcePack* m_pPack = nullptr;
    const UiFont* m_pFont = nullptr;
    std::unique_ptr<tp::tanda::CompositionNode> m_Root;
    bool m_bFromAbove = false; // +0x31, how the camera looked when it began
    bool m_bIsInPicture = false;
};
