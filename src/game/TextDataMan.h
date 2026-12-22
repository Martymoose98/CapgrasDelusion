#pragma once

#include <map>
#include <string>

#include "game/TextLanguage.h"
#include "libtp/res/ResourcePack.h"

/**
 * @brief The game's texts by number, in one language. The class name is in one of its own error messages (0x1400D7BD0). The files are
 * tables: one text a line, its number and then the nine languages, with tabs between them.
 */
class CTextDataMan
{
public:
    /** @brief The one that the texts of a map take from: 0x1427E0590. The title still has one of its own. */
    static CTextDataMan& GetInstance(void);

    /** @brief The PACK with the texts of the menus, and the file in it. */
    static constexpr const char* kCommonPackName = "snow/text/text_common";
    static constexpr const char* kCommonFileName = "nier_text.txd";

    /** @brief 0x1400D7BD0 with 0x1400D7310 (read), without putting the player's name in the place of <NIER>. */
    bool Load(const tp::res::ResourcePack& Pack, const char* FileName, TextLanguage Language);

    /** @brief "<NoText>" for a number that is not there. 0x1400D71D0 (read). */
    const std::string& Get(int32_t Number) const;
    void Clear(void) noexcept { m_Texts.clear(); }

private:
    std::map<int32_t, std::string> m_Texts;
};
