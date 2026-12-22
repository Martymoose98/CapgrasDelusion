#include "game/TextDataMan.h"

#include <string_view>

#include "capgras/Log.h"
#include "game/TextTable.h"

CTextDataMan& CTextDataMan::GetInstance(void)
{
    static CTextDataMan s_Instance;

    return s_Instance;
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
    TextRow Row;

    while (TakeTextRow(Rest, Row))
    {
        std::string_view Text;

        for (uint32_t Column = 0; Column < static_cast<uint32_t>(Language); ++Column)
        {
            Text = TakeTextColumn(Row.m_Columns);
        }

        // Of two rows with one number, retail finds the first.
        m_Texts.emplace(Row.m_Number, Text);
    }

    return !m_Texts.empty();
}

const std::string& CTextDataMan::Get(int32_t Number) const
{
    static const std::string s_NoText = "<NoText>";
    const auto Found = m_Texts.find(Number);

    return Found != m_Texts.end() ? Found->second : s_NoText;
}
