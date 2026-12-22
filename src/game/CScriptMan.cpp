#include "game/CScriptMan.h"

#include <algorithm>
#include <cctype>

#include "game/AssetManager.h"
#include "libtp/res/Kpk.h"
#include "libtp/res/ResFile.h"

CScriptMan& CScriptMan::GetInstance(void)
{
    static CScriptMan s_Instance;

    return s_Instance;
}

void CScriptMan::Load(const char* Name)
{
    Unload();
    m_Name = Name;
    std::transform(m_Name.begin(), m_Name.end(), m_Name.begin(), [](unsigned char Letter) { return static_cast<char>(toupper(Letter)); });
    m_Pack = AssetManager::GetInstance().Load(AssetManager::Owner::Script, ("snow/script/" + m_Name).c_str());
}

void CScriptMan::OpenTables(void)
{
    static constexpr const char* kEndings[Table_Count] = { ".settbll", "_CAMERA.settbll" };
    static constexpr size_t kLongestName = 31; // the packages cut their names there, and so does retail

    const auto* const pFile = m_Pack && m_Pack->IsReady()
                                  ? dynamic_cast<const tp::res::ResFile*>(m_Pack->Find(tp::fnd::HashTextPtr((m_Name + ".pak").c_str())))
                                  : nullptr;

    if (pFile == nullptr)
    {
        return;
    }

    const tp::res::Kpk Parts(pFile->GetHeader());

    for (int32_t Which = 0; Which < Table_Count; ++Which)
    {
        const std::string PartName = (m_Name + kEndings[Which]).substr(0, kLongestName);
        m_Tables[Which] = ScriptTable(Parts.GetBytes(Parts.Find(PartName.c_str())));
    }
}

void CScriptMan::Unload(void) noexcept
{
    m_Tables = {};
    m_Pack.Reset();
}

bool CScriptMan::FindPoint(int32_t Number, tp::K_MATH::CMatrix& Point) const noexcept
{
    return std::any_of(m_Tables.begin(), m_Tables.end(),
                       [Number, &Point](const ScriptTable& Table) { return Table.FindPoint(Number, Point); });
}
