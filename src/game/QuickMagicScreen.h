#pragma once

#include "game/HomePages.h"
#include "game/TandaScreen.h"

/**
 * @brief Menu number 19: the home menu with nothing but the magic on the buttons, for who holds the home's button down for a second.
 * QuickMagicEditSequence in retail (0x1404A6580, 0x1404A6800 and 0x1404A7050, read).
 */
class QuickMagicScreen final : public TandaScreen
{
public:
    using TandaScreen::TandaScreen;

protected:
    std::vector<const char*> GetPackNames(void) const override;
    bool CreatePicture(void) override;
    void UpdateMenu(const MenuInput& Input, float DeltaSeconds) override;
    void Release(void) override { m_Page = {}; }

private:
    HomeMagicPage m_Page;
};
