#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"

/**
 * @brief Holds the PACKs of the map, so that they stay as long as the map does, however many ask for one. Class name and singleton from
 * RTTI (vtable 0x140C85F08).
 */
class AssetManager
{
public:
    /** @brief Which of its lists holds a PACK. The numbers are retail's at the callers named, the names ours. */
    enum class Owner : uint32_t
    {
        Always = 0,        // the only list that outlives a map (0x140664400)
        Level = 2,         // the level and its meshes: 0x1400F2DC0, 0x1400F30D0
        InstancedMesh = 3, // 0x14061B130
        Script = 5,        // 0x140415610
        EventScene = 6,    // 0x140395BC0
        Count = 7,
    };

    /** @brief 0x1400F26B0 (read). */
    static AssetManager& GetInstance(void);

    /** @brief The PACK called Name, which is asked for and kept if no list has it. 0x140664A10 (read). */
    tp::fnd::SharedHandle<tp::res::ResourcePack> Load(Owner List, const char* Name);

    /** @brief Null when no list has it. 0x140664160 (read). */
    const tp::fnd::SharedHandle<tp::res::ResourcePack>* Find(const char* Name) const noexcept;

    /** @brief Whether anything of a list is not there yet. For the scenes' list 0x140663D80 (read at its callers). */
    bool IsLoading(Owner List) const noexcept;

    /** @brief Lets go of all in one list. 0x1406649F0 (read at its callers). */
    void Release(Owner List) noexcept { m_Lists[static_cast<size_t>(List)].clear(); }

    /** @brief Lets go of what belongs to the map. 0x140664400 (read). */
    void ReleaseMap(void) noexcept;

    /** @brief Lets go of everything, before the PACKs themselves go. Ours. */
    void Finalize(void) noexcept { m_Lists = {}; }

private:
    struct AssetInfo
    {
        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack;
        std::string m_Name;
    };

    std::array<std::vector<AssetInfo>, static_cast<size_t>(Owner::Count)> m_Lists; // +0x2A0E8
};
