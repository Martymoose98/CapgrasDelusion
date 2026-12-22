#pragma once

#include <cstdint>
#include <map>
#include <set>

#include "libtp/res/ResourcePack.h"

namespace snow
{

/**
 * @brief The numbers the game calls its sounds by. Class name from RTTI, where it is a map from a number to its parameters; the list is the
 * PACK param/xon/sound_list, whose names begin with the number: se000002_core_sys_decide_02. Voices are called by the names of their lines.
 */
class SoundMap
{
public:
    static constexpr const char* kPackName = "param/xon/sound_list";

    /** @brief False when the PACK holds no list. */
    bool Initialize(const tp::res::ResourcePack& Pack);

    /** @brief The hash of the sound's or the music's event; 0 for a number that is not in the list. */
    uint32_t FindEffect(uint32_t Number) const { return Find(m_Effects, Number); }
    uint32_t FindMusic(uint32_t Number) const { return Find(m_Music, Number); }

    /** @brief The event of a voice, by its name in small letters; 0 when it is not in the list. 0x1406D1790 (read). */
    uint32_t FindVoice(const char* Name) const noexcept;
    size_t GetVoiceCount(void) const noexcept { return m_Voices.size(); }

private:
    using Numbers = std::map<uint32_t, uint32_t>;

    static uint32_t Find(const Numbers& Known, uint32_t Number);

    Numbers m_Effects;
    Numbers m_Music;
    std::set<uint32_t> m_Voices; // hashes; their names have no numbers
};

} // namespace snow
