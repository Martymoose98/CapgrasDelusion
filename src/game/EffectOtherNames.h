#pragma once

#include <cstdint>
#include <string>

#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/xon/Bxon.h"

/** @brief The payload of the files in param/effect/effect_another_name. The type's name and number are the files'. */
struct EffectAnotherNamePackage
{
    static constexpr uint32_t kTypeId = 0x7E7D65C6;

    struct Row
    {
        tp::xon::hash_utf8_ptr m_Name;
        uint32_t m_Unknown08[2];
        tp::fnd::RelPtr<char> m_OtherName;
    };

    uint32_t m_Count;
    tp::fnd::RelPtr<Row> m_Rows; // by hash
};

static_assert(sizeof(EffectAnotherNamePackage::Row) == 20);

/**
 * @brief Effects that stand in for others in a map: in the last fight of ending E nearly all of the player's look different. A script
 * chooses the table and says when it counts. In retail a part of SnowEffectMan (0x1432F1E10 and 0x14372A0B8); the name is ours.
 */
class EffectOtherNames
{
public:
    /** @brief Asks for the tables, once. */
    void Load(void);
    bool IsLoading(void) const noexcept { return m_Pack && m_Pack->IsLoading(); }

    /** @brief The table that counts from now on, by its name without ".bxon". One that is not there changes nothing. 0x140359860 (read). */
    void Choose(const char* Table);

    /** @brief 0x140359850 (read). Off at the beginning, and when a map ends. */
    void SetInUse(bool Value) noexcept { m_bIsInUse = Value; }

    /** @brief The name to be used for an effect: mostly its own. In 0x140357810 and 0x140358910 (read). */
    const char* Find(const char* EffectName) const;

private:
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack;
    std::string m_Table; // with its ending
    bool m_bIsInUse = false;
};
