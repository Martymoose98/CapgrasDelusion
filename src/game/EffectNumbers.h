#pragma once

#include <cstdint>
#include <vector>

#include "libtp/fnd/RelPtr.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/res/ResourcePack.h"

/** @brief A list of effect_num_table.bxon and its four sisters. */
struct EffectNumberTable
{
    struct Row
    {
        tp::fnd::RelPtr<char> m_Name;
        int32_t m_Number; // -1 for none
        tp::fnd::RelPtr<char> m_Comment;
        uint8_t m_bLocked; // such an effect is never made (0x1403573E0, read)
        uint8_t m_FillerD[3];
    };

    uint32_t m_Count;
    tp::fnd::RelPtr<Row> m_Rows;
};

static_assert(sizeof(EffectNumberTable::Row) == 16);
static_assert(sizeof(EffectNumberTable) == 8);

/** @brief The five tables differ in nothing but their type. The names and ids are the files'. */
template <uint32_t TypeId>
struct TableOfType : EffectNumberTable
{
    static constexpr uint32_t kTypeId = TypeId;
};

using SnowEftNumTable = TableOfType<0xDBFACCD1>;
using SnowStageEftNumTable = TableOfType<0x9C6726FF>;
using SnowEventEftNumTable = TableOfType<0xEBA84F19>;
using SnowEventUniqueEftNumTable = TableOfType<0x5436063E>;
using SnowOthersEftNumTable = TableOfType<0x568AF722>;

/** @brief The payload of efd_info.bxon: a name for each row, or none. The type name and id are the file's. */
struct tpEffectResourceInfo
{
    static constexpr uint32_t kTypeId = 0x780DDB39;

    uint32_t m_Count;
    tp::fnd::RelPtr<tp::fnd::RelPtr<char>> m_Names;
};

static_assert(sizeof(tpEffectResourceInfo) == 8);

/** @brief The numbers by which the scripts and the older code know effects: param/effect/effect_number_table. */
class EffectNumbers
{
public:
    static constexpr uint32_t kNumberCount = 0x4000; // retail's array, in 0x1403573E0

    /** @brief Asks for the tables, once. */
    void Load(void);

    bool IsLoading(void) const noexcept { return m_Pack && m_Pack->IsLoading(); }
    bool IsReady(void) const noexcept { return m_Pack && m_Pack->IsReady(); }

    /** @brief The numbers of an effect by its name, in all tables, without those that are locked. */
    std::vector<uint32_t> Find(const char* EffectName) const;

private:
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack;
};
