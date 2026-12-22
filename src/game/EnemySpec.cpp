#include "game/EnemySpec.h"

#include "game/AssetManager.h"
#include "libtp/fnd/Hash.h"
#include "libtp/xon/ResXon.h"

namespace snow
{

EnemySpecs& EnemySpecs::GetInstance(void)
{
    static EnemySpecs s_Instance;

    return s_Instance;
}

void EnemySpecs::LoadFiles(void)
{
    if (!m_File)
    {
        m_File = AssetManager::GetInstance().Load(AssetManager::Owner::Always, "param/enemy/snow_enemy_spec");
    }
}

const CycropsSpec& EnemySpecs::GetCycrops(void) const noexcept
{
    static const CycropsSpec s_WithoutFile = {};

    const auto* const pFile =
        m_File && m_File->IsReady()
            ? dynamic_cast<const tp::xon::ResXon*>(m_File->Find(tp::fnd::HashTextPtr("snow_enemy_spec.bxon")))
            : nullptr;
    const EnemySpecPackage* const pAll = pFile != nullptr ? pFile->GetPayload<EnemySpecPackage>() : nullptr;

    return pAll != nullptr ? pAll->m_Cycrops : s_WithoutFile;
}

} // namespace snow
