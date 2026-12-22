#include "game/TextTags.h"

#include "capgras/Log.h"
#include "game/TextTable.h"

std::string ExpandTextTags(std::string_view Text)
{
    // Retail's too as long as the player has not given a name; the save's name comes with the saves.
    static constexpr std::string_view kPlayerName = "NIER";
    static constexpr std::string_view kNameTag = "NIER";
    std::string Shown;

    while (!Text.empty())
    {
        const size_t Length = Text.size();
        const std::string_view Before = TakeTextUntil(Text, "<");
        Shown += Before;

        // Without a bracket that was all of it.
        if (Before.size() == Length)
        {
            break;
        }

        // One that is never closed is no tag.
        if (Text.find('>') == std::string_view::npos)
        {
            Shown += '<';
            continue;
        }

        const std::string_view Tag = TakeTextUntil(Text, ">");

        if (Tag == kNameTag)
        {
            Shown += kPlayerName;
        }
        else if (Tag.find("FONT") != std::string_view::npos)
        {
            capgras::NotBuilt(0x1404A84A0, "other letters inside a text: slanted, bold, coloured or of another size");
        }
        else
        {
            capgras::NotBuilt(0x1412EBE30, "a tag inside a text that is not about its letters");
        }
    }

    return Shown;
}
