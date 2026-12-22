#include "game/TalkPages.h"

#include <algorithm>

#include "capgras/Log.h"
#include "game/TextTable.h"
#include "game/TextTags.h"

/** @brief Ours: what stands in a text for a stop while it is broken into lines. The font has no letters for them. */
static constexpr char kButtonCode = 1;
static constexpr char kTimeCode = 2;

/** @brief A text whose stops are codes, and what belongs to them. */
struct CodedText
{
    std::vector<std::string> m_Pages = { {} };
    std::vector<float> m_Seconds; // of the kTimeCodes, in their order
    std::vector<TalkChoice> m_Choices;
};

static CodedText ReadTags(std::string_view Text)
{
    static constexpr std::string_view kStop = "<STOP>";
    static constexpr std::string_view kPage = "<PAGE>";
    static constexpr std::string_view kWait = "<WAIT=";
    static constexpr std::string_view kList = "<LIST";
    static constexpr std::string_view kListEnd = "</LIST>";
    static constexpr std::string_view kScript = "<SCRIPT=";
    static constexpr std::string_view kScriptEnd = "</SCRIPT>";
    CodedText Coded;

    while (!Text.empty())
    {
        if (Text.starts_with(kStop))
        {
            Coded.m_Pages.back() += kButtonCode;
            Text.remove_prefix(kStop.size());
        }
        else if (Text.starts_with(kPage))
        {
            Coded.m_Pages.emplace_back();
            Text.remove_prefix(kPage.size());

            // The line that the tag stood on is over with it.
            Text.remove_prefix(Text.starts_with('\n') ? 1 : 0);
        }
        else if (Text.starts_with(kWait))
        {
            Text.remove_prefix(kWait.size());
            Coded.m_Pages.back() += kTimeCode;
            Coded.m_Seconds.push_back(ReadTextNumber(TakeTextUntil(Text, ">"), 0.0f));
        }
        else if (Text.starts_with(kList))
        {
            Text.remove_prefix(kList.size());
            std::string_view Number = TakeTextUntil(Text, ">");
            Number.remove_prefix(Number.starts_with('=') ? 1 : 0);
            Coded.m_Choices.push_back({ ReadTextNumber(Number, TalkChoice::kEnds), ExpandTextTags(TakeTextUntil(Text, kListEnd)),
                                         TalkChoice::kNoPlace });
            Text.remove_prefix(Text.starts_with('\n') ? 1 : 0);
        }
        else if (Text.starts_with(kScript))
        {
            Text.remove_prefix(kScript.size());
            const int32_t Place = ReadTextNumber(TakeTextUntil(Text, ">"), TalkChoice::kNoPlace);
            Coded.m_Choices.push_back({ TalkChoice::kEnds, ExpandTextTags(TakeTextUntil(Text, kScriptEnd)), Place });
            Text.remove_prefix(Text.starts_with('\n') ? 1 : 0);
        }
        else
        {
            const size_t Next = Text.find('<', 1);
            Coded.m_Pages.back() += Text.substr(0, Next);
            Text.remove_prefix(std::min(Next, Text.size()));
        }
    }

    return Coded;
}

/** @brief A page's lines in one, cut at the codes. */
static TalkPage MakePage(const std::string& Coded, std::vector<float>::const_iterator& Seconds)
{
    TalkPage Page;
    std::string Shown;

    for (const char Letter : Coded)
    {
        if (Letter == kButtonCode)
        {
            Page.m_Pieces.push_back({ Shown, TalkStop::Button, 0.0f });
        }
        else if (Letter == kTimeCode)
        {
            Page.m_Pieces.push_back({ Shown, TalkStop::Time, *Seconds++ });
        }
        else
        {
            Shown += Letter;
        }
    }

    Page.m_Pieces.push_back({ std::move(Shown), TalkStop::Page, 0.0f });

    return Page;
}

std::vector<TalkPage> MakeTalkPages(std::string_view Text, size_t LineCount, const TextBreaker& Break)
{
    CodedText Coded = ReadTags(Text);
    std::vector<float>::const_iterator Seconds = Coded.m_Seconds.begin();
    std::vector<TalkPage> Pages;

    for (const std::string& Whole : Coded.m_Pages)
    {
        const std::vector<std::string> Lines = Break(ExpandTextTags(Whole));
        std::string Page;
        size_t Count = 0;

        for (const std::string& Line : Lines)
        {
            if (Count == LineCount)
            {
                Pages.push_back(MakePage(Page, Seconds));
                Page.clear();
                Count = 0;
            }

            Page += Count > 0 ? "\n" : "";
            Page += Line;
            ++Count;
        }

        Pages.push_back(MakePage(Page, Seconds));
    }

    if (!Coded.m_Choices.empty())
    {
        Pages.back().m_Pieces.back().m_Stop = TalkStop::Choice;
        Pages.back().m_Choices = std::move(Coded.m_Choices);
    }

    return Pages;
}
