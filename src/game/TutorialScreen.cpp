#include "game/TutorialScreen.h"

#include <optional>

#include "game/GameProgress.h"
#include "game/MapInfoWindow.h"
#include "game/MenuParams.h"
#include "game/MenuParts.h"
#include "game/OptionScreen.h"

using tp::tanda::CompositionNode;
using News = GameProgress::News;

/** @brief The number of a page about playing among the information windows: they begin with these. */
static constexpr int32_t kFirstTutorial = 2000;

/** @brief All of them, how to move, how to fight, the menus, and the rest: the book has the same words, and one kind more (inferred). */
static constexpr int32_t kKindTexts[] = { 30037100, 30037200, 30037300, 30037500, 30037600 };

static constexpr const char* kExplanation = "explanation_system";

std::vector<const char*> TutorialScreen::GetPackNames(void) const
{
    return { OptionScreen::kPackName,    OptionScreen::kBackPackName, menu_parts::kLinePackName, menu_parts::kArrowPackName,
             menu_parts::kCheckPackName, menu_parts::kNewPackName,    menu_parts::kIconPackName };
}

bool TutorialScreen::CreatePicture(void)
{
    static constexpr int32_t kKindHeading = 30037000;
    static constexpr const char* kList = "menu_select_scroll_list";

    m_Tools.m_pLook = &BookLook::kDark;
    AddRoot(OptionScreen::kBackPackName, "back.tanda", "system_back");
    CompositionNode* const pRoot = AddRoot(OptionScreen::kPackName, "setting.tanda", "system_all");
    m_pMenu = pRoot != nullptr ? pRoot->FindComposition("system_tutorial") : nullptr;
    const CompositionNode* const pKinds = m_pMenu != nullptr ? m_pMenu->FindComposition("tu_category") : nullptr;
    const CompositionNode* const pPages = m_pMenu != nullptr ? m_pMenu->FindComposition("tu_list") : nullptr;
    m_pPage = m_pMenu != nullptr ? m_pMenu->FindComposition("tu_detail") : nullptr;

    if (pKinds == nullptr || pPages == nullptr || m_pPage == nullptr || !m_Kinds.Create(m_Tools, *pKinds, kList, "") ||
        !m_Pages.Create(m_Tools, *pPages, kList, "") || !m_Text.Create(m_Tools, *m_pPage, "detail_txt", ""))
    {
        return false;
    }

    std::vector<BookRow> Kinds;

    for (const int32_t Text : kKindTexts)
    {
        Kinds.push_back({ .m_Number = static_cast<int32_t>(Kinds.size()), .m_Name = GetText(Text) });
    }

    BookTools::SetShown(*pRoot, "system_option", false);
    m_Tools.SetText(*pKinds, "title_w_txt_01", kKindHeading);
    m_Kinds.SetRows(std::move(Kinds));
    m_State = State::Kinds;
    pRoot->PlayMarker("show", true);
    m_pMenu->PlayMarker("open", true);
    ShowHelp(0);
    m_Tools.PlaySe(BookSound::Open);

    return true;
}

void TutorialScreen::Release(void)
{
    m_pMenu = nullptr;
    m_pPage = nullptr;
    m_Kinds = {};
    m_Pages = {};
    m_Text = {};
}

/** @brief The line at the lower edge; without a text it goes. */
void TutorialScreen::ShowHelp(int32_t Text)
{
    const CompositionNode* const pHelp = m_pMenu->FindComposition(kExplanation);

    if (pHelp == nullptr)
    {
        return;
    }

    if (Text != 0)
    {
        m_Tools.SetText(*pHelp, "explanation_txt", Text);
        m_pMenu->FindComposition(kExplanation)->PlayMarker("open");
    }
    else
    {
        m_pMenu->FindComposition(kExplanation)->PlayMarker("hide");
    }
}

/** @brief Those that have been there once, as in the book. */
std::vector<BookRow> TutorialScreen::MakePages(void) const
{
    static constexpr int32_t kNone = 6640100;

    const GameProgress& Progress = GameProgress::GetInstance();
    std::vector<BookRow> Rows;

    for (const int32_t Number : MenuParams::GetInstance().GetKaineTutorials(static_cast<size_t>(m_Kinds.GetCursor())))
    {
        const int32_t Tutorial = Number - kFirstTutorial;
        const std::optional<InfoWindowText> Page =
            Progress.HasSeenTutorial(Tutorial) ? MapInfoWindow::GetInstance().FindText(Number) : std::nullopt;

        if (Page && !Page->m_Title.empty())
        {
            Rows.push_back({ .m_Number = Number, .m_Name = Page->m_Title, .m_bIsNew = Progress.IsNew(News::Tutorial, Tutorial) });
        }
    }

    if (Rows.empty())
    {
        Rows.push_back({ .m_Name = GetText(kNone), .m_bIsNothing = true });
    }

    return Rows;
}

void TutorialScreen::OpenPages(void)
{
    static constexpr int32_t kPagesHeading = 6640000;

    m_Tools.SetText(*m_pMenu->FindComposition("tu_list"), "title_w_txt_01", kPagesHeading);
    m_Pages.SetRows(MakePages());
    m_pMenu->PlayMarker("list_open", true);
    m_Tools.PlaySe(BookSound::Choose);
    m_State = State::Pages;
}

void TutorialScreen::OpenText(void)
{
    BookRow& Row = m_Pages.GetRow();
    const std::optional<InfoWindowText> Page = !Row.m_bIsNothing ? MapInfoWindow::GetInstance().FindText(Row.m_Number) : std::nullopt;

    if (!Page)
    {
        return;
    }

    GameProgress::GetInstance().SetNew(News::Tutorial, Row.m_Number - kFirstTutorial, false);
    Row.m_bIsNew = false;
    m_Pages.Show();
    m_Tools.SetText(*m_pPage, "title_w_txt_01", Page->m_Title);
    m_Text.SetText(Page->m_Text);
    m_pMenu->PlayMarker("detail_open", true);
    m_Tools.PlaySe(BookSound::Choose);
    m_State = State::Text;
}

void TutorialScreen::UpdateMenu(const MenuInput& Input, float DeltaSeconds)
{
    static constexpr int32_t kPageLines = 6;
    static constexpr int32_t kKindHelp = 6600800;
    static constexpr int32_t kPageHelp = 6640200;

    if (IsClosing())
    {
        return;
    }

    if (Input.IsCancelPressed())
    {
        m_Tools.PlaySe(BookSound::Back);

        switch (m_State)
        {
        case State::Kinds:
            m_pMenu->PlayMarker("close", true);
            Close();
            SetGameHeld(false);
            return;

        case State::Pages:
            m_pMenu->PlayMarker("list_close", true);
            m_State = State::Kinds;
            break;

        case State::Text:
            m_pMenu->PlayMarker("detail_close", true);
            m_State = State::Pages;
            break;
        }
    }
    else if (m_State == State::Text)
    {
        m_Text.Move(Input, DeltaSeconds, kPageLines);
    }
    else
    {
        BookList& List = m_State == State::Kinds ? m_Kinds : m_Pages;
        List.Move(Input, DeltaSeconds);

        if (List.IsChosen(Input) && m_State == State::Kinds)
        {
            OpenPages();
        }
        else if (List.IsChosen(Input))
        {
            OpenText();
        }
    }

    const bool HasPage = m_State == State::Pages && !m_Pages.GetRow().m_bIsNothing;
    ShowHelp(m_State == State::Kinds ? kKindHelp : HasPage ? kPageHelp : 0);
    m_Help.Show(m_State != State::Text ? std::span<const ButtonHelp::Entry>(book_help::kDialog)
                : m_Text.CanMove()     ? std::span<const ButtonHelp::Entry>(book_help::kScroll)
                                       : std::span<const ButtonHelp::Entry>(book_help::kOnlyBack));
}
