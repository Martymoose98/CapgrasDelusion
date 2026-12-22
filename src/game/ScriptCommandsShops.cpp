#include "capgras/Log.h"
#include "game/GameMenus.h"
#include "game/ScriptCommands.h"
#include "game/ShopRegister.h"

/**
 * @file
 * @brief The commands for shops. A map's script says at its start what is on sale; whoever sells it calls the menu from the function that
 * the script has given them in the place of a talk.
 */

/** @brief The number, the kind and a third one. 0x140701AD0 (read). */
static void SetShopInfo(ScriptCall& Call)
{
    ShopRegister::GetInstance().Set(Call.GetInt(0), static_cast<ShopRegister::Kind>(Call.GetInt(1)), Call.GetInt(2));
}

/** @brief 0x140701C00 (read). */
static void SetShopTitle(ScriptCall& Call)
{
    ShopRegister::GetInstance().SetTitle(Call.GetInt(0), Call.GetInt(1));
}

/** @brief The shop, a thing and the share of its price. 0x1406E4400 (read). */
static void AddShopItem(ScriptCall& Call)
{
    ShopRegister::GetInstance().AddItem(Call.GetInt(0), Call.GetInt(1), Call.GetFloat(2));
}

/** @brief 0x14070AA10 (read), which waits until the menu is closed. */
static bool StartShop(ScriptCall& Call)
{
    static constexpr int32_t kEndAwaited = 1;

    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        const ShopRegister::Shop* const pShop = ShopRegister::GetInstance().Find(Call.GetInt(0));
        Call.m_State.m_Step = kEndAwaited;

        if (pShop == nullptr)
        {
            return false;
        }

        capgras::Log("shop %d opens with %zu things", Call.GetInt(0), pShop->m_Items.size());

        GameMenus::GetInstance().OpenShop(*pShop);
    }

    return GameMenus::GetInstance().IsShopOpen();
}

static constexpr ScriptCommand kCommands[] = {
    { "_AddShopItem", &AddShopItem },
    { "_SetShopInfo", &SetShopInfo },
    { "_SetShopTitle", &SetShopTitle },
    { "_StartShop", &StartShop },
};

std::span<const ScriptCommand> GetShopCommands(void) noexcept
{
    return kCommands;
}
