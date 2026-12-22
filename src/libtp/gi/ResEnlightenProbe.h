#pragma once

#include "libtp/res/Resource.h"

namespace tp::gi
{

/** @brief A .ps_sse of a loaded PACK: RuntimeManager::AddProbeSet takes its bytes. Class name from RTTI. */
class ResEnlightenProbe final : public res::Resource
{
public:
    void Init(void) override {}
    void Release(void) override {}
};

} // namespace tp::gi
