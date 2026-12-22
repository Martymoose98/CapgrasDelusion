#pragma once

#include <cstdint>
#include <span>

#include "libtp/res/ResourcePack.h"

/** @brief A thing that the player can have. 64 bytes in the file; what is not named was not read. */
struct ItemRecord
{
    int32_t m_Number;
    int32_t m_Unknown_04;
    int32_t m_Unknown_08;
    int32_t m_NameText;        // in nier_text.txd; 0x1403B5D70 (read)
    int32_t m_DescriptionText; // inferred from the numbers, which go with those of the names
    int32_t m_Unknown_14[11];
};

static_assert(sizeof(ItemRecord) == 64);

/** @brief All things of the game, by number. Class name from its own error messages (0x1403B48A0). */
class CItemDatabase
{
public:
    static constexpr const char* kPackName = "snow/struct2bin/nier_item_itdll";

    static CItemDatabase& GetInstance(void);

    /** @brief 0x1403B48A0 (read). The PACK must stay. */
    bool Load(const tp::res::ResourcePack& Pack);
    void Clear(void) noexcept { m_Records = {}; }

    /** @brief Null for a number that is none. A part of 0x1403B4810 (read). */
    const ItemRecord* Find(int32_t Number) const noexcept;

private:
    CItemDatabase(void) = default;

    std::span<const ItemRecord> m_Records;
};
