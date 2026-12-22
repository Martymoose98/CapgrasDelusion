#include "libtp/fnd/Hash.h"

namespace tp::fnd
{

static constexpr uint32_t kFnvOffsetBasis = 0x811C9DC5;
static constexpr uint32_t kFnvPrime = 0x01000193;

uint32_t HashText(const char* Text) noexcept
{
    uint32_t Hash = kFnvOffsetBasis;

    for (; *Text != '\0'; ++Text)
    {
        Hash *= kFnvPrime;
        Hash ^= static_cast<uint8_t>(*Text);
    }

    return Hash;
}

} // namespace tp::fnd
