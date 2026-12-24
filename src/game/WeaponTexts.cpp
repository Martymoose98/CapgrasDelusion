#include "game/WeaponTexts.h"

std::array<weapon_texts::Value, weapon_texts::kLines> weapon_texts::GetValues(const snow::WeaponSpec* pWeapon, int32_t Level,
                                                                                const CTextDataMan& Texts)
{
    static constexpr int32_t kAllOfIt = 100; // percent
    static constexpr int32_t kPlusText = 6113000;
    static constexpr int32_t kPercentText = 1601000;
    static constexpr int32_t kLightestText = 6302800; // and heavier ones behind it, one for every hundred
    static constexpr int32_t kOffTheScaleText = 6304100;
    static constexpr int32_t kNextText = 100;

    const snow::WeaponStrength* const pStrength = pWeapon != nullptr ? pWeapon->GetStrength(Level) : nullptr;

    if (pStrength == nullptr)
    {
        return {};
    }

    const int32_t Class = snow::GetWeightClass(pWeapon->m_Kind, pStrength->m_Weight);
    const int32_t WeightText = Class > 0 ? kLightestText + (snow::kLightest - Class) * kNextText : kOffTheScaleText;

    const int32_t Magic = pStrength->m_Magic - kAllOfIt;

    return { Value{ std::to_string(pStrength->m_Attack), pStrength->m_Attack },
             Value{ Texts.Get(kPlusText) + std::to_string(Magic) + Texts.Get(kPercentText), Magic },
             Value{ Texts.Get(WeightText), WeightText } };
}
