#include "game/SceneBoot.h"

#include "capgras/Log.h"
#include "game/GameApplication.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/xon/ResXon.h"

using tp::fwk::ResourceManager;

bool SceneBoot::OnSceneInitialize(void)
{
    ResourceManager& Resources = ResourceManager::GetInstance();
    m_Resident = Resources.Load("system/graphic/gx_resident");
    m_Common = Resources.Load("param/common/boot");
    m_DebugCommon = Resources.Load("param/debug/develop_common");

    return true;
}

void SceneBoot::OnUpdate(const tp::fwk::FrameInfo&)
{
    const bool IsLoading = m_Resident->IsLoading() || m_Common->IsLoading() || m_DebugCommon->IsLoading();

    if (m_bIsDone || IsLoading)
    {
        return;
    }

    capgras::NotBuilt(0x1406656B0, "snow::resource::ResidentResourceManager, which waits here for 55 more resident assets");

    m_bIsDone = true;
    EndScene();
    RegisterEnums();
    GameApplication::OnBootFinished(m_Resident);
}

/** @brief The enumerations that parameter files name, from the developer's pack if there is one. */
void SceneBoot::RegisterEnums(void)
{
    const tp::res::ResourcePack& Source = m_DebugCommon->IsReady() ? *m_DebugCommon : *m_Common;
    const auto* Document = dynamic_cast<const tp::xon::ResXon*>(Source.Find(tp::fnd::HashTextPtr("xonid.bxon")));
    const auto* Bundle = Document != nullptr ? Document->GetPayload<tp::xon::tpXonIDEnumDataBundle>() : nullptr;

    if (Bundle != nullptr)
    {
        capgras::Log("boot: xonid.bxon has %u enumerations", Bundle->m_Count);
        capgras::NotBuilt(0x1407CD460, "handing those enumerations to their classes");
    }
}
