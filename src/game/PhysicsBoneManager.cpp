#include "game/PhysicsBoneManager.h"

#include "game/AssetManager.h"
#include "libtp/xon/ResXon.h"

namespace snow
{

static constexpr const char* kParamPack = "param/xon/physics_bone_overwrite";
static constexpr const char* kParamFile = "physics_bone_param.bxon";

app_physics_bone_manager& app_physics_bone_manager::GetInstance(void)
{
    static app_physics_bone_manager s_Instance;

    return s_Instance;
}

void app_physics_bone_manager::LoadFiles(void)
{
    if (!m_Files)
    {
        m_Files = AssetManager::GetInstance().Load(AssetManager::Owner::Always, kParamPack);
    }
}

const physics_bone_param_package* app_physics_bone_manager::GetValues(void) const noexcept
{
    if (!m_Files || !m_Files->IsReady())
    {
        return nullptr;
    }

    const auto* const pFile = dynamic_cast<const tp::xon::ResXon*>(m_Files->Find(tp::fnd::HashTextPtr(kParamFile)));
    const auto* const pValues = pFile != nullptr ? pFile->GetPayload<physics_bone_param_package>() : nullptr;

    return pValues != nullptr && pValues->IsIntact(pFile->GetHeader()) ? pValues : nullptr;
}

std::string app_physics_bone_manager::GetNewName(const std::string& Model)
{
    struct Pair
    {
        const char* m_Old;
        const char* m_New;
    };

    static constexpr Pair kPairs[] = {
        // 0x1411FDE50 and 0x1411FDE90
        { "nier010", "nier013" },           { "nier-cosa010", "nier-cosa011" }, { "nier-cosb010", "nier-cosb011" },
        { "nier-cosc010", "nier-cosc011" }, { "nier020", "nier025" },           { "nier-cosa020", "nier-cosa021" },
        { "nier-cosb020", "nier-cosb021" }, { "nier-cosc020", "nier-cosc021" },
    };

    for (const Pair& Next : kPairs)
    {
        if (Model == Next.m_Old)
        {
            return Next.m_New;
        }
    }

    return Model;
}

} // namespace snow
