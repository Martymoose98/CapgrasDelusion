#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

/**
 * @brief What the scripts of a map have put on sale. A part of the object at 0x14277EE50, whose name is not known; the name is ours. The
 * menu in which it is bought is ShopMenuRootSequence.
 */
class ShopRegister
{
public:
    static constexpr int32_t kShopCount = 9;

    /** @brief CShopItem buys and sells, CShopCombine makes weapons better (names from RTTI). */
    enum class Kind : int32_t
    {
        Items = 0,
        Weapons = 1,
    };

    struct Item
    {
        int32_t m_Item = 0;
        float m_PriceRate = 1.0f;
    };

    struct Shop
    {
        bool m_bIsThere = false;
        Kind m_Kind = Kind::Items;
        int32_t m_Third_maybe = 0; // the third number of _SetShopInfo: its use was not read
        int32_t m_Title = 1;       // 0 to 10
        std::vector<Item> m_Items;
    };

    static ShopRegister& GetInstance(void);

    /** @brief A shop with this number is there, and empty. One of the other kind is not replaced. 0x1400D16A0 (read). */
    bool Set(int32_t Number, Kind What, int32_t Third);

    /** @brief 0x1400D1840 and 0x1400CEA20 (read). */
    void SetTitle(int32_t Number, int32_t Title) noexcept;

    /** @brief The same thing again only changes its price. 0x1400D1810 and 0x1400D06D0 (read). */
    bool AddItem(int32_t Number, int32_t Item, float PriceRate);

    /** @brief Null for a number without a shop. */
    const Shop* Find(int32_t Number) const noexcept;

    /** @brief At the end of a map. Ours: when retail forgets them was not read. */
    void Clear(void) noexcept { m_Shops = {}; }

private:
    ShopRegister(void) = default;

    Shop* FindShop(int32_t Number) noexcept;

    std::array<Shop, kShopCount> m_Shops;
};
