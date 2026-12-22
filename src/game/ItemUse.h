#pragma once

#include <cstdint>

struct ItemRecord;

/** @brief The player uses a thing: out of a menu, or with a button that it was put on. The name is ours; retail has functions for it. */
class ItemUse
{
public:
    /** @brief Whether it is something that can be used at all. 0x1403B50B0 (read). */
    static bool IsUsable(const ItemRecord& Item) noexcept;

    /** @brief Whether it would do anything now; a menu shows it dark if not. In 0x1403B6FB0 and 0x1406B6C00 (read). */
    static bool CanUse(int32_t Item) noexcept;

    /** @brief Whether the player has anything of the first kind, dear or cheap; a menu asks for it. In 0x1404D76C0 (read). */
    static bool HasUsable(void) noexcept;

    /** @brief 0x1403B6FB0 and 0x1406CF970 (read). @return whether it was used; then there is one less of it */
    static bool Use(int32_t Item);
};
