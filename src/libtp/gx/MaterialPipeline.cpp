#include "libtp/gx/MaterialPipeline.h"

#include <algorithm>

namespace tp::gx
{

static std::vector<const MaterialPipelineInitializerBase*>& GetList(void)
{
    static std::vector<const MaterialPipelineInitializerBase*> s_Passes; // 0x1413A56C0

    return s_Passes;
}

void RegisterMaterialPass(const MaterialPipelineInitializerBase& Pass)
{
    std::vector<const MaterialPipelineInitializerBase*>& Passes = GetList();

    if (std::find(Passes.begin(), Passes.end(), &Pass) == Passes.end())
    {
        Passes.push_back(&Pass);
    }
}

std::span<const MaterialPipelineInitializerBase* const> GetMaterialPasses(void) noexcept
{
    return GetList();
}

} // namespace tp::gx
