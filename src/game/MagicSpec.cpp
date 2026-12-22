#include "game/MagicSpec.h"

#include <iterator>

namespace snow
{

const MagicHead& MagicSpecPackage::GetHead(Wish Which) const noexcept
{
    // By wish: the blast, the lance, the hand, the phantasm, the execution, the wall, the whirlwind and the gluttony.
    static constexpr size_t kOffsets[] = { 0, 0x158, 0x5E8, 0x23EC, 0x2364, 0x1B10, 0x2278, 0x15E8 };

    const size_t Index = static_cast<size_t>(Which) - static_cast<size_t>(Wish::FirstMagic);
    const size_t Offset = Index < std::size(kOffsets) ? kOffsets[Index] : 0;

    return *reinterpret_cast<const MagicHead*>(reinterpret_cast<const uint8_t*>(this) + Offset);
}

} // namespace snow
