#pragma once

#include <cstdint>
#include <span>

#include "libtp/res/ResourcePack.h"

/** @brief A quest. 52 bytes in the file; what is not named was not read. */
struct QuestRecord
{
    int32_t m_Number; // -1 where there is none
    int32_t m_TitleText; // in nier_text.txd
    int32_t m_Unknown_08[9];
    int32_t m_PartCount_maybe; // +0x2C: with fewer than two it counts as none
    int32_t m_Unknown_30;
};

static_assert(sizeof(QuestRecord) == 52);

/** @brief All quests, by number. Retail's object is at 0x144374A00; it has no type information, and the name is ours. */
class QuestTable
{
public:
    static constexpr const char* kPackName = "snow/struct2bin/nier_quest_qstl";

    static QuestTable& GetInstance(void);

    /** @brief The PACK must stay. */
    bool Load(const tp::res::ResourcePack& Pack);
    void Clear(void) noexcept { m_Records = {}; }

    /** @brief Null for a number that is none. 0x1403BA400 (read). */
    const QuestRecord* Find(int32_t Number) const noexcept;

private:
    QuestTable(void) = default;

    std::span<const QuestRecord> m_Records;
};
