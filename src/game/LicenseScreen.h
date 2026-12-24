#pragma once

#include <cstddef>
#include <vector>

#include "game/TandaScreen.h"

/**
 * @brief Menu number 21: pictures with the licences of what the game is made of, and at the end the makers' signs. LicenseRootSequence in
 * retail (vtable 0x140BD5C08), the logic of 0x14046EFB0 (read). It lies over the options, which open and close it.
 */
class LicenseScreen final : public TandaScreen
{
public:
    static constexpr const char* kPackName = "ui/tanda/license/license";

    using TandaScreen::TandaScreen;

protected:
    std::vector<const char*> GetPackNames(void) const override { return { kPackName }; }
    bool HoldsGame(void) const override { return false; }
    bool CreatePicture(void) override;
    void UpdateMenu(const MenuInput& Input, float DeltaSeconds) override;
    void Release(void) override;

private:
    void ShowPage(size_t Page);

    const tp::tanda::CompositionNode* m_pPicture = nullptr;
    tp::tanda::CompositionNode* m_pPages = nullptr;
    tp::tanda::CompositionNode* m_pSigns = nullptr; // the last page
    std::vector<tp::tanda::CompositionNode*> m_Pages;
    size_t m_Page = 0; // +0x88 of the widget
    size_t m_NextPage = 0;
};
