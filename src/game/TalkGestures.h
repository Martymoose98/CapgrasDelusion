#pragma once

#include <array>
#include <cstddef>

/**
 * @brief Who may not move their hands while they talk: a script says so for everybody, or for one of those whom the player has with them.
 * Their mouths move all the same. Four switches from 0x14435AF47 on (read); the name is ours.
 */
class TalkGestures
{
public:
    enum class Who : size_t
    {
        Everybody = 0,
        Player = 1,
        Kaine = 2,
        Snow = 3,
        Count = 4,
    };

    static void Forbid(Who Which, bool Value) noexcept { s_bForbidden[static_cast<size_t>(Which)] = Value; }

    /** @brief 0x14013DA30 and 0x140179700 (read). */
    static bool AreForbidden(Who Which) noexcept
    {
        return s_bForbidden[static_cast<size_t>(Who::Everybody)] || s_bForbidden[static_cast<size_t>(Which)];
    }

private:
    static inline std::array<bool, static_cast<size_t>(Who::Count)> s_bForbidden = {};
};
