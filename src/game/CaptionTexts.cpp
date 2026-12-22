#include "game/CaptionTexts.h"

#include <array>

#include "capgras/Log.h"
#include "game/TextTable.h"

/** @brief The columns of a row. The size and the colour of the letters are in it too, and the same in nearly all. */
enum CaptionColumn : size_t
{
    CaptionColumn_Number = 0,
    CaptionColumn_Place = 1,
    CaptionColumn_Start = 4, // and its end behind it; then the two for the other voices
    CaptionColumn_FadeIn = 8,
    CaptionColumn_FadeOut = 9,
    CaptionColumn_LeftOut = 10,
    CaptionColumn_Text = 11,
    CaptionColumn_Count = 12,
};

bool CaptionTexts::Load(const tp::res::ResourcePack& Pack, const char* Name, TextLanguage Language)
{
    const std::string FileName = std::string(Name) + "." + GetTextFileLanguage(Language) + ".cap";
    const tp::res::Resource* const pFile = Pack.Find(tp::fnd::HashTextPtr(FileName.c_str()));

    if (pFile == nullptr)
    {
        capgras::Log("%s is not in %s", FileName.c_str(), kPackName);
        return false;
    }

    return Read({ reinterpret_cast<const char*>(pFile->GetHeader().data()), pFile->GetHeader().size() });
}

bool CaptionTexts::Read(std::string_view Rows)
{
    CaptionRecord* pRecord = nullptr;

    while (!Rows.empty())
    {
        std::string_view Row = TakeTextUntil(Rows, "\r\n");
        std::array<std::string_view, CaptionColumn_Count> Columns;

        for (std::string_view& Column : Columns)
        {
            Column = TakeTextColumn(Row);
        }

        const int32_t Number = ReadTextNumber(Columns[CaptionColumn_Number], -1);

        // A row without a number is the next sentence of the one above it.
        if (Number >= 0)
        {
            pRecord = &m_Records[Number];
            *pRecord = { Number, {} };
        }

        if (pRecord == nullptr || Columns[CaptionColumn_Start].empty())
        {
            continue;
        }

        // The place is that of all its sentences (0x1400B9E20, read): the files of scenes say it only once.
        const auto Usual = pRecord->m_Sentences.empty() ? CaptionSentence::Place::Black : pRecord->m_Sentences.front().m_Place;
        CaptionSentence& Sentence = pRecord->m_Sentences.emplace_back();
        Sentence.m_Place = static_cast<CaptionSentence::Place>(ReadTextNumber(Columns[CaptionColumn_Place], static_cast<int32_t>(Usual)));

        for (size_t Voice = 0; Voice < std::size(Sentence.m_Starts); ++Voice)
        {
            Sentence.m_Starts[Voice] = ReadTextNumber(Columns[CaptionColumn_Start + 2 * Voice], 0.0f);
            Sentence.m_Ends[Voice] = ReadTextNumber(Columns[CaptionColumn_Start + 2 * Voice + 1], 0.0f);
        }

        Sentence.m_FadeIn = ReadTextNumber(Columns[CaptionColumn_FadeIn], 0.0f);
        Sentence.m_FadeOut = ReadTextNumber(Columns[CaptionColumn_FadeOut], 0.0f);
        Sentence.m_bIsLeftOut = ReadTextNumber(Columns[CaptionColumn_LeftOut], 0) != 0;
        Sentence.m_Text = Columns[CaptionColumn_Text];
    }

    return pRecord != nullptr;
}

const CaptionRecord* CaptionTexts::Find(int32_t Number) const noexcept
{
    const auto Found = m_Records.find(Number);

    return Found != m_Records.end() ? &Found->second : nullptr;
}
