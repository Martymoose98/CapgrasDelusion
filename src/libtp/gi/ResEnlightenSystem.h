#pragma once

#include "libtp/res/Resource.h"

namespace tp::gi
{

/** @brief A .system_sse of a loaded PACK: RuntimeManager::AddSystem takes its bytes. Class name from RTTI. */
class ResEnlightenSystem final : public res::Resource
{
public:
    void Init(void) override {}
    void Release(void) override {}
};

} // namespace tp::gi
