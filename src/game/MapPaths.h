#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "game/PathGraph.h"
#include "libtp/fnd/SharedHandle.h"

namespace tp::res
{
class ResourcePack;
}

/**
 * @brief The nets of paths of the level. The PACK snow/path/ai_path_all has up to three for each, <level>_ai_path000 to 002. In retail a
 * part of the object at 0x14112D4B0, without type information; the name is ours.
 */
class MapPaths
{
public:
    /** @brief The number in the name of the file. */
    enum class Net : uint32_t
    {
        Enemies = 0, // inferred: 0x1401E43C0 asks for it
        People = 1,  // 0x1401EFDC0 (read)
        Sounds = 2,  // 0x140421710 (read)
        Count = 3,
    };

    static MapPaths& GetInstance(void);

    void LoadFiles(void);
    bool IsLoading(void) const noexcept;
    void Finalize(void) noexcept;

    /** @brief A level begins. 0x1402ADA80 (read), for each net. */
    void BeginMap(std::string Level);
    void EndMap(void);

    /** @brief Empty if the level has none of this kind. */
    const PathGraph& Get(Net Which) const noexcept { return m_Nets[static_cast<size_t>(Which)]; }

private:
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Files;
    std::array<PathGraph, static_cast<size_t>(Net::Count)> m_Nets;
};
