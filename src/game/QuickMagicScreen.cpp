#include "game/QuickMagicScreen.h"

#include <iterator>

#include "game/GameProgress.h"
#include "game/MenuParts.h"
#include "game/SystemHomeScreen.h"
#include "game/TaskSound.h"

using tp::tanda::CompositionNode;

static constexpr uint32_t kOpenSound = 15;
static constexpr uint32_t kCloseSound = 16;

std::vector<const char*> QuickMagicScreen::GetPackNames(void) const
{
    return { SystemHomeScreen::kPackName, SystemHomeScreen::kBackPackName, menu_parts::kCirclePackName, menu_parts::kArrowPackName };
}

bool QuickMagicScreen::CreatePicture(void)
{
    static constexpr const char* kOtherLayers[] = { "status_txt", "quest_txt" };
    static constexpr const char* kButtons[] = { "menu_btn_01", "menu_btn_02", "menu_btn_03", "menu_btn_04" };

    AddRoot(SystemHomeScreen::kBackPackName, "back.tanda", "system_back");
    CompositionNode* const pHome = AddRoot(SystemHomeScreen::kPackName, "home_menu.tanda", "home_menu");
    CompositionNode* const pAll = pHome != nullptr ? pHome->FindComposition("home_menu_all") : nullptr;
    CompositionNode* const pCentral = pAll != nullptr ? pAll->FindComposition("home_btn_group") : nullptr;
    const tp::res::ResourcePack* const pCircles = FindPack(menu_parts::kCirclePackName);

    if (pCentral == nullptr || pCircles == nullptr || !m_Page.Create(m_Tools, *pCircles, *pAll))
    {
        return false;
    }

    // In the middle there is only the button of the home menu that leads here, too.
    for (size_t Index = 0; Index < std::size(kButtons); ++Index)
    {
        HomeRow Button;

        if (!Button.Create(m_Font, *pCircles, *pCentral, kButtons[Index], "circle_s"))
        {
            continue;
        }

        if (Index == 0)
        {
            const HomeMagicTitle Title = HomeMagicTitle::Get();
            Button.SetTexts(GetText(Title.m_Text), GetText(Title.m_Shadow));
            Button.SetChosen(true);
        }
        else
        {
            Button.SetVisible(false);
        }
    }

    BookTools::SetShown(*pCentral, "neutral_img", false);

    for (const char* const pLayer : kOtherLayers)
    {
        BookTools::SetShown(*pAll, pLayer, false);
    }

    pHome->PlayMarker("show", true);
    pCentral->PlayMarker("open", true);
    m_Page.Open();
    TaskSound::GetInstance().PlaySe(kOpenSound);

    return true;
}

void QuickMagicScreen::UpdateMenu(const MenuInput& Input, float DeltaSeconds)
{
    if (IsClosing())
    {
        return;
    }

    m_Help.Show(SystemHomeScreen::kHelp);

    if (m_Page.Update(Input, DeltaSeconds) != HomePageResult::Stays)
    {
        TaskSound::GetInstance().PlaySe(kCloseSound);
        Close();
        SetGameHeld(false);
    }
}
