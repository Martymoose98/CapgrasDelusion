#include "game/ActionCancel.h"

namespace snow
{

static constexpr uint32_t kHeldShift = 16;
static constexpr uint32_t kOthersShift = 32;
static constexpr uint64_t kAllMagic = 0x1FE0; // the wishes 5 to 12
static constexpr uint64_t kAllWishes = 0x7FFF;

uint64_t ActionCancel::GetBit(Wish Which, By Way) noexcept
{
    const uint64_t Bit = uint64_t{ 1 } << static_cast<uint32_t>(Which);

    switch (Way)
    {
    case By::Pressed:
        return Bit;

    case By::Held:
        return Bit << kHeldShift;

    default:
        return Bit | Bit << kHeldShift;
    }
}

uint64_t ActionCancel::GetMask(What Which, By Way) noexcept
{
    static constexpr uint64_t kAllOthers = (uint64_t{ 1 } << static_cast<uint32_t>(What::Everything)) - 1;
    const uint64_t Other = uint64_t{ 1 } << (kOthersShift + static_cast<uint32_t>(Which));

    switch (Which)
    {
    case What::Light:
        return GetBit(Wish::Light, Way);

    case What::Heavy:
        return GetBit(Wish::Heavy, Way);

    case What::Finisher:
        return GetBit(Wish::Finisher, By::Both);

    case What::Dodge:
        return GetBit(Wish::Dodge, By::Both);

    case What::Guard:
        return GetBit(Wish::Guard, By::Both);

    case What::KaineSpin:
        return GetBit(Wish::KaineSpin, By::Both);

    case What::KaineDash:
        return GetBit(Wish::KaineDash, By::Both);

    case What::Magic:
        return kAllMagic | kAllMagic << kHeldShift;

    case What::MagicAndCharge:
        return GetMask(What::Magic, Way) | GetMask(What::Charge, Way);

    case What::Everything:
        return kAllWishes | kAllWishes << kHeldShift | kAllOthers << kOthersShift;

    default:
        return Other;
    }
}

void ActionCancel::Set(What Which, By Way, bool Value) noexcept
{
    const uint64_t Mask = GetMask(Which, Way);
    m_Bits = Value ? m_Bits | Mask : m_Bits & ~Mask;
}

void ActionCancel::SetForAction(What Which, By Way, bool Value) noexcept
{
    const uint64_t Before = m_Bits;
    Set(Which, Way, Value);

    const uint64_t New = (Before ^ m_Bits) & ~m_ChangedByAction;
    m_ChangedByAction |= New;
    m_BeforeAction |= Before & New;
}

void ActionCancel::EndAction(void) noexcept
{
    m_Bits = (m_Bits & ~m_ChangedByAction) | m_BeforeAction;
    m_ChangedByAction = 0;
    m_BeforeAction = 0;
}

} // namespace snow
