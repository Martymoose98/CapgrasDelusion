#include "game/TextTags.h"

#include "capgras/Log.h"
#include "game/GameProgress.h"
#include "game/TextTable.h"

std::string ExpandTextTags(std::string_view Text)
{
    static constexpr std::string_view kNameTag = "NIER";

    // Ours for a game that nobody has begun: there is no name yet. Retail has a switch that puts the same one in place of any.
    const std::string_view GivenName = GameProgress::GetInstance().GetData().m_PlayerName;
    const std::string_view PlayerName = !GivenName.empty() ? GivenName : kNameTag;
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
            Shown += PlayerName;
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
