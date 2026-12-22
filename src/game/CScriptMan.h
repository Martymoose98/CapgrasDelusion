#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "game/ScriptTable.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"

/**
 * @brief The scripts of a map. Class name from RTTI (vtable 0x140BA6988, a CTask). Built so far: the tables that come with a script, for
 * the places in them; no script runs yet.
 */
class CScriptMan
{
public:
    static CScriptMan& GetInstance(void);

    /** @brief Asks for a script with its tables. Most levels have one of their own name. 0x140415610 (read). */
    void Load(const char* Name);
    bool IsLoading(void) const noexcept { return m_Pack && m_Pack->IsLoading(); }

    /** @brief The part of 0x140415150 (read) that has to do with the tables; the rest of it starts the program. */
    void OpenTables(void);

    /** @brief At the end of the map. */
    void Unload(void) noexcept;

    /** @brief A point of either table by its number. 0x14041E0F0 (read). */
    bool FindPoint(int32_t Number, tp::K_MATH::CMatrix& Point) const noexcept;

    /** @brief The map's own table, and the one with its cameras; without sheets if there is none. */
    enum Table : int32_t
    {
        Table_Map,
        Table_Camera,
        Table_Count,
    };

    const ScriptTable& GetTable(Table Which) const noexcept { return m_Tables[Which]; }

private:
    std::string m_Name;                                  // +0x172C, in capitals
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack; // +0x1917B0
    std::array<ScriptTable, Table_Count> m_Tables;       // +0x1917C0
};
