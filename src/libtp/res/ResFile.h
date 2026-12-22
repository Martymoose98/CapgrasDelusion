#pragma once

#include "libtp/res/Resource.h"

namespace tp::res
{

/** @brief A file of a loaded PACK whose bytes are used as they are. Class name from RTTI (vtable 0x140CD7818). */
class ResFile final : public Resource
{
public:
    void Init(void) override {}
    void Release(void) override {}
};

} // namespace tp::res
