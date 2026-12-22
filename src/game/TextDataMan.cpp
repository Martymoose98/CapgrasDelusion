#include "game/TextDataMan.h"

#include <charconv>
#include <string_view>

#include "capgras/Log.h"

static constexpr std::string_view kLineEnd = "\r\n";
static constexpr char kColumnEnd = '\t';

/** @brief The text before the next End, which is taken off together with it. */
static std::string_view TakeUntil(std::string_view& Rest, std::string_view End)
{
    const size_t Position = Rest.find(End);
    const std::string_view Taken = Rest.substr(0, Position);
    Rest.remove_prefix(Position != std::string_view::npos ? Position + End.size() : Rest.size());

    return Taken;
}

bool CTextDataMan::Load(const tp::res::ResourcePack& Pack, const char* FileName, TextLanguage Language)
{
    const tp::res::Resource* File = Pack.Find(tp::fnd::HashTextPtr(FileName));

    if (File == nullptr)
    {
        capgras::Log("no texts: %s is not in its PACK", FileName);
        return false;
    }

    std::string_view Rest(reinterpret_cast<const char*>(File->GetHeader().data()), File->GetHeader().size());

    while (!Rest.empty())
    {
        std::string_view Row = TakeUntil(Rest, kLineEnd);
        const std::string_view NumberText = TakeUntil(Row, { &kColumnEnd, 1 });
        int32_t Number = 0;

        // Retail also knows numbers with 0x; this file has none.
        if (std::from_chars(NumberText.data(), NumberText.data() + NumberText.size(), Number).ec != std::errc())
        {
            continue;
        }

        std::string_view Text;

        for (uint32_t Column = 0; Column < static_cast<uint32_t>(Language); ++Column)
        {
            Text = TakeUntil(Row, { &kColumnEnd, 1 });
        }

        // Of two rows with one number, retail finds the first.
        m_Texts.emplace(Number, Text);
    }

    return !m_Texts.empty();
}

const std::string& CTextDataMan::Get(int32_t Number) const
{
    static const std::string s_NoText = "<NoText>";
    const auto Found = m_Texts.find(Number);

    return Found != m_Texts.end() ? Found->second : s_NoText;
}
