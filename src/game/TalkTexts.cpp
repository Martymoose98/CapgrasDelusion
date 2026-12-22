#include "game/TalkTexts.h"

#include <array>

#include "capgras/Log.h"
#include "game/TextTable.h"

/** @brief The columns of a row. The size of the letters and their pace are in it too, and empty in all files but for one row. */
enum TalkColumn : size_t
{
    TalkColumn_Number = 0,
    TalkColumn_Next = 1,
    TalkColumn_Kind = 2,
    TalkColumn_Reach = 3,
    TalkColumn_Staged = 4,
    TalkColumn_Voice = 5,
    TalkColumn_StartCalls = 8,
    TalkColumn_EndCalls = 9,
    TalkColumn_Turn = 10,
    TalkColumn_Listener = 11,
    TalkColumn_Speaker = 12,
    TalkColumn_LeftOut = 13,
    TalkColumn_Talker = 14,
    TalkColumn_Text = 15,
    TalkColumn_Count = 16,
};

bool TalkTexts::Load(const tp::res::ResourcePack& Pack, const char* Name, TextLanguage Language)
{
    const std::string FileName = std::string(Name) + "." + GetTextFileLanguage(Language) + ".tkd";
    const tp::res::Resource* const pFile = Pack.Find(tp::fnd::HashTextPtr(FileName.c_str()));

    if (pFile == nullptr)
    {
        capgras::Log("%s is not in %s", FileName.c_str(), kPackName);
        return false;
    }

    return Read({ reinterpret_cast<const char*>(pFile->GetHeader().data()), pFile->GetHeader().size() });
}

bool TalkTexts::Read(std::string_view Rows)
{
    TalkRecord* pRecord = nullptr;

    while (!Rows.empty())
    {
        std::string_view Row = TakeTextUntil(Rows, "\r\n");
        std::array<std::string_view, TalkColumn_Count> Columns;

        for (std::string_view& Column : Columns)
        {
            Column = TakeTextColumn(Row);
        }

        const int32_t Number = ReadTextNumber(Columns[TalkColumn_Number], TalkRecord::kNone);

        // A row without a number is the next sentence of the one above it.
        if (Number != TalkRecord::kNone)
        {
            pRecord = &m_Records[Number];
            *pRecord = {};
            pRecord->m_Number = Number;
            pRecord->m_Next = ReadTextNumber(Columns[TalkColumn_Next], TalkRecord::kNone);
            pRecord->m_Kind = static_cast<TalkRecord::Kind>(ReadTextNumber(Columns[TalkColumn_Kind], 0));
            pRecord->m_Reach = static_cast<TalkRecord::Reach>(ReadTextNumber(Columns[TalkColumn_Reach], 0));
            pRecord->m_bIsStaged = ReadTextNumber(Columns[TalkColumn_Staged], 0) == 1;
        }

        if (pRecord == nullptr || Columns[TalkColumn_Turn].empty())
        {
            continue;
        }

        TalkSentence& Sentence = pRecord->m_Sentences.emplace_back();
        Sentence.m_Voice = Columns[TalkColumn_Voice];
        Sentence.m_StartCalls = Columns[TalkColumn_StartCalls];
        Sentence.m_EndCalls = Columns[TalkColumn_EndCalls];
        Sentence.m_Turn = static_cast<TalkSentence::Turn>(ReadTextNumber(Columns[TalkColumn_Turn], -1));
        Sentence.m_Listener = ReadTextNumber(Columns[TalkColumn_Listener], TalkSentence::kNobody);
        Sentence.m_Speaker = ReadTextNumber(Columns[TalkColumn_Speaker], TalkSentence::kNobody);
        Sentence.m_bIsLeftOut = ReadTextNumber(Columns[TalkColumn_LeftOut], 0) != 0;
        Sentence.m_Talker = ReadTextNumber(Columns[TalkColumn_Talker], Sentence.m_Talker);
        Sentence.m_Text = Columns[TalkColumn_Text];
    }

    return pRecord != nullptr;
}

const TalkRecord* TalkTexts::Find(int32_t Number) const noexcept
{
    const auto Found = m_Records.find(Number);

    return Found != m_Records.end() ? &Found->second : nullptr;
}
