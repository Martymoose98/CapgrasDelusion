#include "game/RadioTexts.h"

#include <array>
#include <charconv>
#include <string_view>

#include "capgras/Log.h"
#include "game/TextLanguage.h"
#include "game/TextTable.h"

/** @brief The columns of a row. */
enum RadioColumn : size_t
{
    RadioColumn_Number = 0,
    RadioColumn_Next = 1,
    RadioColumn_Importance = 2,
    RadioColumn_Kind = 3,
    RadioColumn_Voice = 4,
    RadioColumn_Seconds = 5,
    RadioColumn_StartCalls = 7,
    RadioColumn_EndCalls = 8,
    RadioColumn_LeftOut = 9,
    RadioColumn_Talker = 10,
    RadioColumn_Text = 11,
    RadioColumn_Count = 12,
};

template <typename Number>
static Number ReadColumn(std::string_view Column, Number Missing) noexcept
{
    Number Value = Missing;
    std::from_chars(Column.data(), Column.data() + Column.size(), Value);

    return Value;
}

bool RadioTexts::Load(const tp::res::ResourcePack& Pack, const char* Name, TextLanguage Language)
{
    const std::string FileName = std::string(Name) + "." + GetTextFileLanguage(Language) + ".raw";
    const tp::res::Resource* const pFile = Pack.Find(tp::fnd::HashTextPtr(FileName.c_str()));

    if (pFile == nullptr)
    {
        capgras::Log("%s is not in %s", FileName.c_str(), kPackName);
        return false;
    }

    return Read({ reinterpret_cast<const char*>(pFile->GetHeader().data()), pFile->GetHeader().size() });
}

bool RadioTexts::Read(std::string_view Rows)
{
    RadioRecord* pRecord = nullptr;

    while (!Rows.empty())
    {
        std::string_view Row = TakeTextUntil(Rows, "\r\n");
        std::array<std::string_view, RadioColumn_Count> Columns;

        for (std::string_view& Column : Columns)
        {
            Column = TakeTextColumn(Row);
        }

        const int32_t Number = ReadColumn(Columns[RadioColumn_Number], RadioRecord::kNone);

        // A row without a number is the next sentence of the one above it.
        if (Number != RadioRecord::kNone)
        {
            pRecord = &m_Records[Number];
            pRecord->m_Number = Number;
            pRecord->m_Next = ReadColumn(Columns[RadioColumn_Next], RadioRecord::kNone);
            pRecord->m_Importance = ReadColumn(Columns[RadioColumn_Importance], 0);
            pRecord->m_Sentences.clear();
        }

        if (pRecord == nullptr || Columns[RadioColumn_Kind].empty())
        {
            continue;
        }

        RadioSentence& Sentence = pRecord->m_Sentences.emplace_back();
        Sentence.m_bLastsAsVoice = Columns[RadioColumn_Kind] == "STREAM";
        Sentence.m_Talker = ReadColumn(Columns[RadioColumn_Talker], Sentence.m_Talker);
        Sentence.m_Seconds = ReadColumn(Columns[RadioColumn_Seconds], Sentence.m_Seconds);
        Sentence.m_Voice = Columns[RadioColumn_Voice];
        Sentence.m_StartCalls = Columns[RadioColumn_StartCalls];
        Sentence.m_EndCalls = Columns[RadioColumn_EndCalls];
        Sentence.m_Text = Columns[RadioColumn_Text];
        Sentence.m_bIsLeftOut = ReadColumn(Columns[RadioColumn_LeftOut], 0) != 0;
    }

    return pRecord != nullptr;
}

const RadioRecord* RadioTexts::Find(int32_t Number) const noexcept
{
    const auto Found = m_Records.find(Number);

    return Found != m_Records.end() ? &Found->second : nullptr;
}
