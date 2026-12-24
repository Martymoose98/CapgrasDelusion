#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>

#include "game/UiFont.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"

/**
 * @brief The name of a thing over the player who has got it, for two seconds. Two pictures take turns, so that one can still go while the
 * next one comes. A part of the object at 0x144B81A00, where each is a CItemGetImage (class name from RTTI, vtable 0x140BCD168); the name
 * is ours. Not built: what is said when the bag is full (CItemGetFailImage), and of weapons.
 */
class ItemNotes
{
public:
    static constexpr const char* kPackName = "ui/tanda/event/event_item_get";

    static ItemNotes& GetInstance(void);

    /** @param Icon the place for the picture in front of a name, the same as in the menus */
    void SetFiles(const tp::res::ResourcePack& Pack, const tp::res::ResourcePack& Icon, const UiFont& Font) noexcept;
    void Finalize(void) noexcept;

    /** @brief 0x140464BD0 (read), of its five kinds the usual one. As long as neither picture is free it waits. */
    void Show(int32_t Item);

    /** @brief 0x140463BC0 for each, and 0x1404644E0 for those who wait (read). */
    void Update(float DeltaSeconds);

    /** @brief At the end of a map. */
    void Clear(void) noexcept;

    /** @brief Null where there is nothing to see. */
    std::array<const tp::tanda::CompositionNode*, 2> GetRoots(void) const noexcept;

private:
    struct Note
    {
        std::unique_ptr<tp::tanda::CompositionNode> m_Root;
        float m_Seconds = 0.0f;    // +0x50
        bool m_bFromAbove = false; // +0x41, how the camera looked when it began
        bool m_bIsInPicture = false;
        bool m_bCloses = false;

        void Close(void);
    };

    ItemNotes(void) = default;

    void Begin(int32_t Item);
    void UpdateNote(Note& Which, float DeltaSeconds) const;

    const tp::res::ResourcePack* m_pPack = nullptr;
    const tp::res::ResourcePack* m_pIcon = nullptr;
    const UiFont* m_pFont = nullptr;
    std::array<Note, 2> m_Notes;
    size_t m_Next = 0;              // +0x140
    std::deque<int32_t> m_Waiting;  // +0xD60
};
