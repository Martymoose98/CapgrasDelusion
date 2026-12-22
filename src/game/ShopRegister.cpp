#include "game/ShopRegister.h"

#include <algorithm>

ShopRegister& ShopRegister::GetInstance(void)
{
    static ShopRegister s_Instance;

    return s_Instance;
}

ShopRegister::Shop* ShopRegister::FindShop(int32_t Number) noexcept
{
    const bool IsThere = Number >= 0 && Number < kShopCount && m_Shops[static_cast<size_t>(Number)].m_bIsThere;

    return IsThere ? &m_Shops[static_cast<size_t>(Number)] : nullptr;
}

const ShopRegister::Shop* ShopRegister::Find(int32_t Number) const noexcept
{
    return const_cast<ShopRegister*>(this)->FindShop(Number);
}

bool ShopRegister::Set(int32_t Number, Kind What, int32_t Third)
{
    if (Number < 0 || Number >= kShopCount || (What != Kind::Items && What != Kind::Weapons))
    {
        return false;
    }

    Shop& Changed = m_Shops[static_cast<size_t>(Number)];

    if (Changed.m_bIsThere && Changed.m_Kind != What)
    {
        return false;
    }

    Changed = {};
    Changed.m_bIsThere = true;
    Changed.m_Kind = What;
    Changed.m_Third_maybe = Third;

    return true;
}

void ShopRegister::SetTitle(int32_t Number, int32_t Title) noexcept
{
    static constexpr int32_t kLastTitle = 10;
    static constexpr int32_t kUsualTitle = 1;

    if (Shop* const pShop = FindShop(Number))
    {
        pShop->m_Title = Title >= 0 && Title <= kLastTitle ? Title : kUsualTitle;
    }
}

bool ShopRegister::AddItem(int32_t Number, int32_t Item, float PriceRate)
{
    Shop* const pShop = FindShop(Number);

    if (pShop == nullptr || pShop->m_Kind != Kind::Items || Item < 0)
    {
        return false;
    }

    const float Rate = std::max(PriceRate, 0.0f);
    const auto Known = std::find_if(pShop->m_Items.begin(), pShop->m_Items.end(),
                                    [Item](const ShopRegister::Item& Entry) { return Entry.m_Item == Item; });

    if (Known != pShop->m_Items.end())
    {
        Known->m_PriceRate = Rate;
    }
    else
    {
        pShop->m_Items.push_back({ Item, Rate });
    }

    return true;
}
