#include "game/LicenseScreen.h"

#include <cstdio>
#include <string>

using tp::tanda::CompositionNode;

/** @brief The file has pages for every machine; these are the ones that 0x14046F200 (read) takes here, in this order. */
static constexpr const char* kPages[] = { "common_01", "common_02", "common_03", "common_04",     "common_05",
                                          "common_06", "common_07", "common_08", "pc_durango_01", "pc_durango_02" };

/** @brief The number of a page, with two digits. */
static std::string GetPageNumber(size_t Number)
{
    static constexpr size_t kLongest = 16;
    char Text[kLongest];
    snprintf(Text, sizeof(Text), "%02d", static_cast<int>(Number));

    return Text;
}

bool LicenseScreen::CreatePicture(void)
{
    m_pPicture = AddRoot(kPackName, "license.tanda", "license");
    m_pPages = m_pPicture != nullptr ? m_pPicture->FindComposition("detail_img_all") : nullptr;
    m_pSigns = m_pPicture != nullptr ? m_pPicture->FindComposition("logo") : nullptr;

    if (m_pPages == nullptr || m_pSigns == nullptr)
    {
        return false;
    }

    for (const auto& Child : m_pPages->GetChildren())
    {
        Child->SetVisible(false);
    }

    for (const char* const pName : kPages)
    {
        if (CompositionNode* const pPage = m_pPages->FindComposition(pName))
        {
            m_Pages.push_back(pPage);
        }
    }

    m_pPages->PlayMarker("hide");
    m_pSigns->PlayMarker("hide");
    m_Font.SetText(*m_pPicture, "page_txt_r", GetPageNumber(m_Pages.size() + 1));
    ShowPage(0);
    m_Help.Show(book_help::kPage);

    return true;
}

void LicenseScreen::Release(void)
{
    m_pPicture = nullptr;
    m_pPages = nullptr;
    m_pSigns = nullptr;
    m_Pages.clear();
}

/** @brief 0x14046F870 with 0x14046FB30 (read). */
void LicenseScreen::ShowPage(size_t Page)
{
    for (size_t Index = 0; Index < m_Pages.size(); ++Index)
    {
        m_Pages[Index]->SetVisible(Index == Page);
    }

    m_Page = Page;
    m_NextPage = Page;
    m_Font.SetText(*m_pPicture, "page_txt_l", GetPageNumber(Page + 1));
    (Page < m_Pages.size() ? m_pPages : m_pSigns)->PlayMarker("open", true);
}

/** @brief A page fades before the next one comes; none follows the last, and none comes before the first. */
void LicenseScreen::UpdateMenu(const MenuInput& Input, float)
{
    if (IsClosing())
    {
        return;
    }

    if (m_NextPage != m_Page)
    {
        CompositionNode* const pShown = m_Page < m_Pages.size() ? m_pPages : m_pSigns;

        if (pShown->IsAtMarker("hide"))
        {
            ShowPage(m_NextPage);
        }

        return;
    }

    if (Input.IsLeftPressed() && m_Page > 0)
    {
        m_NextPage = m_Page - 1;
    }
    else if (Input.IsRightPressed() && m_Page < m_Pages.size())
    {
        m_NextPage = m_Page + 1;
    }
    else if (Input.IsCancelPressed())
    {
        m_Tools.PlaySe(BookSound::Back);
        Close();
    }

    if (m_NextPage != m_Page)
    {
        (m_Page < m_Pages.size() ? m_pPages : m_pSigns)->PlayMarker("close", true);
        m_Tools.PlaySe(BookSound::Step);
    }
}
