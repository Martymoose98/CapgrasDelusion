#include "game/TextTags.h"

#include <cstdio>
#include <optional>

#include "capgras/Log.h"
#include "game/CItemDatabase.h"
#include "game/GameProgress.h"
#include "game/QuestTable.h"
#include "game/TextDataMan.h"
#include "game/TextTable.h"

static constexpr std::string_view kNameTag = "NIER";

/** @brief Ours for a game that nobody has begun: there is no name yet. Retail has a switch that puts the same one in place of any. */
static std::string_view GetPlayerName(void) noexcept
{
    const std::string_view GivenName = GameProgress::GetInstance().GetData().m_PlayerName;

    return !GivenName.empty() ? GivenName : kNameTag;
}

std::string ExpandTextTags(std::string_view Text)
{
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
            Shown += GetPlayerName();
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

/** @brief The numbers that come with a text, one after the other. */
class ParameterReader
{
public:
    explicit ParameterReader(std::span<const int32_t> Parameters) noexcept : m_Rest(Parameters) {}

    bool Has(size_t Count) const noexcept { return m_Rest.size() >= Count; }

    int32_t Take(void) noexcept
    {
        const int32_t Value = m_Rest.front();
        m_Rest = m_Rest.subspan(1);

        return Value;
    }

private:
    std::span<const int32_t> m_Rest;
};

/** @brief 0x1400D92E0 (read): the name, and how many in brackets if it is not one. */
static std::string GetItemText(int32_t Number, int32_t Count)
{
    const ItemRecord* const pItem = CItemDatabase::GetInstance().Find(Number);

    if (pItem == nullptr)
    {
        return "<ERROR UNDEFINED ITEM ID = " + std::to_string(Number) + ">";
    }

    const std::string& Name = CTextDataMan::GetInstance().Get(pItem->m_NameText);

    // The Japanese has other brackets, which are not here.
    return Count == 1 ? Name : Name + " (" + std::to_string(Count) + ")";
}

/** @brief 0x1400D95C0 (read). */
static std::string GetQuestText(int32_t Number)
{
    const QuestRecord* const pQuest = QuestTable::GetInstance().Find(Number);

    return pQuest != nullptr ? CTextDataMan::GetInstance().Get(pQuest->m_TitleText)
                             : "<ERROR UNDEFINED QUEST ID = " + std::to_string(Number) + ">";
}

/** @brief 0x1400D9AE0 (read): the number is in hundredths. */
static std::string GetDecimalText(int32_t Number)
{
    static constexpr float kHundredth = 100.0f;
    static constexpr size_t kLongest = 64;
    char Text[kLongest];
    snprintf(Text, sizeof(Text), "%.2f", static_cast<double>(static_cast<float>(Number) / kHundredth));

    return Text;
}

/** @brief What a tag stands for; nothing for one that stays, or whose number is missing. */
static std::optional<std::string> GetTagText(std::string_view Tag, ParameterReader& Parameters)
{
    if (Tag == kNameTag)
    {
        return std::string(GetPlayerName());
    }

    if (Tag == "ITEM" && Parameters.Has(2))
    {
        const int32_t Number = Parameters.Take();

        return GetItemText(Number, Parameters.Take());
    }

    if (!Parameters.Has(1))
    {
        return std::nullopt;
    }

    if (Tag == "TEXT")
    {
        return CTextDataMan::GetInstance().Get(Parameters.Take());
    }

    if (Tag == "QUEST")
    {
        return GetQuestText(Parameters.Take());
    }

    if (Tag == "NUM")
    {
        return std::to_string(Parameters.Take());
    }

    if (Tag == "DEC_1")
    {
        return GetDecimalText(Parameters.Take());
    }

    return std::nullopt;
}

std::string ReplaceTextTags(std::string_view Text, std::span<const int32_t> Parameters)
{
    ParameterReader Reader(Parameters);
    std::string Result;

    while (!Text.empty())
    {
        const size_t End = Text.front() == '<' ? Text.find('>') : std::string_view::npos;
        const std::optional<std::string> New = End != std::string_view::npos ? GetTagText(Text.substr(1, End - 1), Reader) : std::nullopt;

        if (New)
        {
            Result += *New;
            Text.remove_prefix(End + 1);
            continue;
        }

        // As far as the next bracket: what is no such tag stays as it is.
        const std::string_view Part = Text.substr(0, Text.find('<', 1));
        Result += Part;
        Text.remove_prefix(Part.size());
    }

    return Result;
}
