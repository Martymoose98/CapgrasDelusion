#include <algorithm>

#include "game/BookTabs.h"
#include "game/CItemDatabase.h"
#include "game/GameProgress.h"
#include "game/WeaponMan.h"
#include "game/WeaponTexts.h"

/**
 * @file
 * @brief The book's tab for weapons, and the page with their details and stories.
 */

using tp::tanda::CompositionNode;

using News = GameProgress::News;

/** @brief Texts of this tab. 0x14052E670 and 0x140534270 (read). */
enum WeaponPageText : int32_t
{
    WeaponPageText_Level = 6300200,
    WeaponPageText_Weight = 6300300,
    WeaponPageText_Attack = 6300400,
    WeaponPageText_Recipe = 6300600,
    WeaponPageText_Needed = 6300800,
    WeaponPageText_Carried = 6300900,
    WeaponPageText_Equipped = 6301300,
    WeaponPageText_Missing = 6303500,
    WeaponPageText_Arrow = 6303600,
    WeaponPageText_Equip = 6303700,
    WeaponPageText_Details = 6303800,
    WeaponPageText_Magic = 6303900,
    WeaponPageText_Finished = 6304000,
    WeaponPageText_DetailsHeading = 30034900,
    WeaponPageText_Story = 30035000,
    WeaponPageText_StoryHeading = 30035100,
    WeaponPageText_MissingExplanation = 30037700,
};

/** @brief The number in a row for a weapon that the player does not have. */
static constexpr int32_t kMissingWeapon = -1;

static int32_t GetLevel(int32_t Weapon)
{
    const bool IsInside = Weapon >= 0 && Weapon < static_cast<int32_t>(GameSaveData::kWeaponCount);

    return IsInside ? std::max<int32_t>(GameProgress::GetInstance().GetData().m_WeaponLevels[Weapon], 0) : 0;
}

// ---- The page below --------------------------------------------------------------------------------------------------------------

const char* BookWeaponPage::GetIcon(const snow::WeaponSpec& Weapon) noexcept
{
    static constexpr const char* kIcons[] = { "icon_set.wea_01_sword", "icon_set.wea_02_lsword", "icon_set.wea_03_spear" };

    return kIcons[std::min<size_t>(static_cast<size_t>(Weapon.m_Kind), std::size(kIcons) - 1)];
}

std::array<BookTools::Compared, 3> BookWeaponPage::Compare(const BookTools& Tools, int32_t Weapon)
{
    static constexpr int32_t kTitles[] = { WeaponPageText_Attack, WeaponPageText_Magic, WeaponPageText_Weight };

    static_assert(std::size(kTitles) == weapon_texts::kLines);

    const auto GetValues = [&Tools](int32_t Which)
    { return weapon_texts::GetValues(WeaponMan::GetInstance().FindSpec(Which), GetLevel(Which), *Tools.m_pTexts); };

    const int32_t Held = WeaponMan::GetChosen();
    const auto Before = GetValues(Held);
    const auto After = GetValues(Weapon);
    std::array<BookTools::Compared, 3> Lines;

    for (size_t Line = 0; Line < std::size(kTitles); ++Line)
    {
        const bool IsSame = Weapon == Held;
        Lines[Line] = { Tools.GetText(kTitles[Line]), IsSame ? After[Line].m_Text : Before[Line].m_Text,
                        IsSame ? std::string() : After[Line].m_Text };
    }

    return Lines;
}

bool BookWeaponPage::Create(const BookTools& Tools, const CompositionNode& Content)
{
    m_pTools = &Tools;
    m_pDetails = Content.FindComposition("down_weapon_detail");
    m_pStoryPage = Content.FindComposition("down_story");

    const auto CreatePart = [&Tools](const CompositionNode* pPart, WeaponPicture& Picture) -> CompositionNode*
    {
        const CompositionNode* const pView = pPart != nullptr ? pPart->FindComposition("arms_img_view") : nullptr;
        const CompositionNode* const pTitle = pPart != nullptr ? pPart->FindComposition("title_item_txt") : nullptr;

        if (pView != nullptr)
        {
            Picture.Create(*pView, "arms_img", *Tools.m_pWeapon);
        }

        return pTitle != nullptr ? Tools.AttachIcon(*pTitle) : nullptr;
    };

    m_pDetailsIcon = CreatePart(m_pDetails, m_DetailsPicture);
    m_pStoryIcon = CreatePart(m_pStoryPage, m_StoryPicture);

    return m_pStoryPage != nullptr && m_Story.Create(Tools, *m_pStoryPage, "story_detail_txt", "");
}

void BookWeaponPage::Hide(void) const
{
    for (CompositionNode* const pPart : { m_pDetails, m_pStoryPage })
    {
        if (pPart != nullptr)
        {
            pPart->SetVisible(false);
        }
    }
}

/** @brief What the smith would want for the next level, or that there is none. The end of 0x14052E670 (read). */
static void ShowRecipe(const BookTools& Tools, CompositionNode& Recipe, const snow::WeaponSpec& Weapon, int32_t Level)
{
    static constexpr const char* kElements[] = { "element_txt_01", "element_txt_02", "element_txt_03", "element_txt_04" };

    if (Level >= static_cast<int32_t>(snow::WeaponSpec::kLevels) - 1)
    {
        Recipe.PlayMarker("norecipe");
        Tools.SetText(Recipe, "norecipe_txt", WeaponPageText_Finished);

        return;
    }

    Recipe.PlayMarker("arms_recipe");

    if (const CompositionNode* const pHead = Recipe.FindComposition("title_txt"))
    {
        Tools.SetText(*pHead, "item_txt", WeaponPageText_Recipe);
        Tools.SetText(*pHead, "need_num_txt", WeaponPageText_Needed);
        Tools.SetText(*pHead, "have_num_txt", WeaponPageText_Carried);
    }

    const snow::WeaponUpgrade& Next = Weapon.m_Upgrades[Level];

    // What it comes to: a level with its attack, and the same for the next one. 0x1405301E0 (read).
    const auto DescribeLevel = [&Tools, &Weapon](int32_t Which) -> std::string
    {
        return Tools.GetText(WeaponPageText_Level) + std::to_string(Which + 1) + " " + Tools.GetText(WeaponPageText_Attack) + " " +
               std::to_string(Weapon.GetStrength(Which)->m_Attack);
    };

    Tools.SetText(Recipe, "before_txt", DescribeLevel(Level));
    Tools.SetText(Recipe, "arrow_txt", WeaponPageText_Arrow);
    Tools.SetText(Recipe, "after_txt", DescribeLevel(Level + 1));

    for (size_t Index = 0; Index < std::size(kElements); ++Index)
    {
        const CompositionNode* const pElement = Recipe.FindComposition(kElements[Index]);
        const ItemRecord* const pItem =
            Index < std::size(Next.m_Needs) ? CItemDatabase::GetInstance().Find(Next.m_Needs[Index].m_Item) : nullptr;

        if (pElement == nullptr)
        {
            continue;
        }

        const int32_t Needed = pItem != nullptr ? Next.m_Needs[Index].m_Count : 0;
        const int32_t Carried = pItem != nullptr ? GameProgress::GetInstance().GetItemCount(pItem->m_Number) : 0;
        Tools.SetText(*pElement, "item_txt", pItem != nullptr ? Tools.GetText(pItem->m_NameText) : std::string());
        Tools.SetText(*pElement, "need_num_txt", pItem != nullptr ? std::to_string(Needed) : std::string());
        Tools.SetText(*pElement, "have_num_txt", pItem != nullptr ? std::to_string(Carried) : std::string());

        for (const char* const pLayer : { "item_txt", "need_num_txt", "have_num_txt" })
        {
            Tools.SetGrey(*pElement, pLayer, Carried < Needed);
        }
    }
}

void BookWeaponPage::ShowDetails(int32_t Weapon)
{
    static constexpr const char* kLines[] = { "weapon_detail_txt_02", "weapon_detail_txt_03", "weapon_detail_txt_04" };

    const snow::WeaponSpec* const pWeapon = WeaponMan::GetInstance().FindSpec(Weapon);
    Hide();

    if (m_pDetails == nullptr || pWeapon == nullptr)
    {
        return;
    }

    const BookTools& Tools = *m_pTools;
    const int32_t Level = GetLevel(Weapon);
    m_pDetails->SetVisible(true);
    m_pDetails->PlayMarker("show");
    Tools.SetHeading(*m_pDetails, "title_item_txt", Tools.GetText(pWeapon->m_NameText));
    BookTools::ShowIcon(m_pDetailsIcon, GetIcon(*pWeapon));
    m_DetailsPicture.Show(*pWeapon, Level);
    Tools.SetText(*m_pDetails, "flavor_txt", pWeapon->m_DescriptionTexts[Level]);

    const auto WriteLine = [&Tools, this](const char* Layer, const BookTools::Compared& What)
    {
        if (const CompositionNode* const pLine = m_pDetails->FindComposition(Layer))
        {
            const bool HasAfter = !What.m_After.empty();
            Tools.SetText(*pLine, "title_txt", What.m_Title);
            Tools.SetText(*pLine, "detail_num_txt_01", What.m_Before);
            Tools.SetText(*pLine, "arrow_txt", HasAfter ? Tools.GetText(WeaponPageText_Arrow) : std::string());
            Tools.SetText(*pLine, "detail_num_txt_02", What.m_After);
        }
    };

    WriteLine("weapon_detail_txt_01", { Tools.GetText(WeaponPageText_Level) + std::to_string(Level + 1), {}, {} });

    const std::array<BookTools::Compared, 3> Values = Compare(Tools, Weapon);

    for (size_t Line = 0; Line < std::size(kLines); ++Line)
    {
        WriteLine(kLines[Line], Values[Line]);
    }

    if (CompositionNode* const pRecipe = m_pDetails->FindComposition("explanation_b"))
    {
        ShowRecipe(Tools, *pRecipe, *pWeapon, Level);
    }
}

/** @brief 0x1405339A0 (read in part): every level that the weapon has adds a piece to its story. */
void BookWeaponPage::ShowStory(int32_t Weapon)
{
    const snow::WeaponSpec* const pWeapon = WeaponMan::GetInstance().FindSpec(Weapon);
    Hide();

    if (m_pStoryPage == nullptr || pWeapon == nullptr)
    {
        return;
    }

    const int32_t Level = GetLevel(Weapon);
    std::string Story;

    for (int32_t Piece = 0; Piece <= Level; ++Piece)
    {
        Story += (Piece > 0 ? "\n\n" : "") + m_pTools->GetText(pWeapon->m_StoryTexts[Piece]);
        GameProgress::GetInstance().SetNew(News::Story, Weapon * static_cast<int32_t>(snow::WeaponSpec::kLevels) + Piece, false);
    }

    m_pStoryPage->SetVisible(true);
    m_pTools->SetHeading(*m_pStoryPage, "title_item_txt", m_pTools->GetText(pWeapon->m_NameText));
    BookTools::ShowIcon(m_pStoryIcon, GetIcon(*pWeapon));
    m_StoryPicture.Show(*pWeapon, Level);
    m_Story.SetText(Story);
}

// ---- The tab ---------------------------------------------------------------------------------------------------------------------

bool BookWeapons::Create(void)
{
    if (!CreateLists("menu_weapon") || !m_Dialog.Create(GetTools(), *m_pContent) || !m_Page.Create(GetTools(), *m_pContent))
    {
        return false;
    }

    GetTools().AttachTitleIcon(*m_pContent, "title_txt_icon_02");
    m_Page.Hide();

    return true;
}

int32_t BookWeapons::GetHeading(bool IsOverKinds) const { return IsOverKinds ? 6300000 : 6300100; }

std::vector<BookRow> BookWeapons::MakeWeaponKinds(const BookTools& Tools)
{
    static constexpr int32_t kFirstKindText = 6301500; // all of them, then the three kinds
    static constexpr const char* kIcons[] = { nullptr, "icon_set.wea_01_sword", "icon_set.wea_02_lsword", "icon_set.wea_03_spear" };

    std::vector<BookRow> Rows;
    const size_t Count = GameProgress::GetInstance().IsSecondHalf() ? std::size(kIcons) : 1; // in 0x1404FC510 (read)

    for (size_t Kind = 0; Kind < Count; ++Kind)
    {
        const auto Number = static_cast<int32_t>(Kind);
        Rows.push_back({ .m_Number = Number,
                         .m_Name = Tools.GetText(kFirstKindText + Number * BookTools::kNextText),
                         .m_pIcon = kIcons[Kind] != nullptr ? kIcons[Kind] : Tools.GetAllIcon() });
    }

    return Rows;
}

std::vector<BookRow> BookWeapons::MakeRows(size_t Kind) const
{
    const GameProgress& Progress = GameProgress::GetInstance();
    std::vector<BookRow> Rows;
    size_t Missing = 0;

    for (int32_t Weapon = 0; Weapon < static_cast<int32_t>(GameSaveData::kWeaponCount); ++Weapon)
    {
        const snow::WeaponSpec* const pSpec = WeaponMan::GetInstance().FindSpec(Weapon);

        if (pSpec == nullptr || (Kind != 0 && static_cast<size_t>(pSpec->m_Kind) + 1 != Kind))
        {
            continue;
        }

        if (Progress.GetData().m_WeaponLevels[Weapon] < 0)
        {
            Missing += pSpec->m_IsNotCounted == 0 ? 1 : 0;
            continue;
        }

        Rows.push_back({ .m_Number = Weapon,
                         .m_Name = GetTools().GetText(pSpec->m_NameText),
                         .m_Right = GetTools().GetText(WeaponPageText_Level) + std::to_string(GetLevel(Weapon) + 1),
                         .m_pIcon = BookWeaponPage::GetIcon(*pSpec),
                         .m_bIsNew = Progress.IsNew(News::Weapon, Weapon),
                         .m_bIsChecked = Weapon == WeaponMan::GetChosen() });
    }

    // Behind the others, a row for each that is missing (0x140502710, read in part).
    Rows.insert(Rows.end(), Missing,
                { .m_Number = kMissingWeapon, .m_Name = GetTools().GetText(WeaponPageText_Missing), .m_bIsNothing = true });

    return Rows;
}

int32_t BookWeapons::GetShare(void)
{
    static constexpr int32_t kPercent = 100;

    int32_t Owned = 0;
    int32_t All = 0;

    for (int32_t Weapon = 0; Weapon < static_cast<int32_t>(GameSaveData::kWeaponCount); ++Weapon)
    {
        const snow::WeaponSpec* const pSpec = WeaponMan::GetInstance().FindSpec(Weapon);

        if (pSpec != nullptr && pSpec->m_IsNotCounted == 0)
        {
            ++All;
            Owned += GameProgress::GetInstance().GetData().m_WeaponLevels[Weapon] >= 0 ? 1 : 0;
        }
    }

    return All > 0 ? kPercent * Owned / All : 0;
}

void BookWeapons::ShowBox(void)
{
    static constexpr int32_t kFirstKindExplanation = 6301900;
    static constexpr int32_t kShareTitle = 6302300;
    static constexpr int32_t kShareUnit = 6302400;

    const bool IsOverKinds = m_State == State::Kinds;
    BookTools::SetShown(*m_pContent, "collect_txt", IsOverKinds);

    if (const CompositionNode* const pShare = IsOverKinds ? m_pContent->FindComposition("collect_txt") : nullptr)
    {
        GetTools().SetText(*pShare, "title_txt", kShareTitle);
        GetTools().SetText(*pShare, "num_txt", std::to_string(GetShare()));
        GetTools().SetText(*pShare, "per_txt", kShareUnit);
    }

    if (IsOverKinds)
    {
        GetTools().ShowBox(kFirstKindExplanation + m_Kinds.GetCursor() * BookTools::kNextText);
    }
    else if (m_State == State::Page)
    {
        GetTools().HideBox();
    }
    else if (m_Rows.GetRow().m_bIsNothing)
    {
        GetTools().ShowBox(WeaponPageText_MissingExplanation);
    }
    else
    {
        GetTools().ShowBox(BookWeaponPage::Compare(GetTools(), m_Rows.GetRow().m_Number));
    }
}

void BookWeapons::UpdateDialog(const MenuInput& Input, float DeltaSeconds)
{
    enum Line : int32_t
    {
        Line_Equip,
        Line_Details,
        Line_Story,
    };

    const int32_t Weapon = m_Rows.GetRow().m_Number;
    m_Dialog.Move(Input, DeltaSeconds);
    const int32_t Choice = m_Dialog.FindChoice(Input);

    if (Input.IsCancelPressed())
    {
        GetTools().PlaySe(BookSound::Back);
        m_Dialog.Close();
        m_State = State::Rows;
    }
    else if (Choice == Line_Equip)
    {
        const bool IsHeld = Weapon == WeaponMan::GetChosen();
        GetTools().PlaySe(IsHeld ? BookSound::Refused : BookSound::TakeWeapon);

        if (!IsHeld)
        {
            WeaponMan::GetInstance().Choose(Weapon);
            m_Dialog.Close();
            m_State = State::Rows;
            RefreshRows();
            ShowBox();
        }
    }
    else if (Choice == Line_Details || Choice == Line_Story)
    {
        m_bShowsStory = Choice == Line_Story;
        m_bShowsStory ? m_Page.ShowStory(Weapon) : m_Page.ShowDetails(Weapon);
        GetTools().SetHeading(*m_pContent, "title_txt_02",
                              GetTools().GetText(m_bShowsStory ? WeaponPageText_StoryHeading : WeaponPageText_DetailsHeading));
        GetTools().PlaySe(BookSound::Choose);
        m_Dialog.Close();
        m_State = State::Page;
        Glide(true);
        ShowBox();
    }
}

void BookWeapons::Update(const MenuInput& Input, float DeltaSeconds)
{
    switch (m_State)
    {
    case State::Kinds:
    case State::Rows:
        if (UpdateLists(Input, DeltaSeconds))
        {
            BookRow& Row = m_Rows.GetRow();
            GetTools().PlaySe(BookSound::Choose);
            GameProgress::GetInstance().SetNew(News::Weapon, Row.m_Number, false);
            Row.m_bIsNew = false;
            m_Rows.Show();
            m_Dialog.Open(m_Rows.GetPlace(),
                          { GetTools().GetText(Row.m_bIsChecked ? WeaponPageText_Equipped : WeaponPageText_Equip),
                            GetTools().GetText(WeaponPageText_Details), GetTools().GetText(WeaponPageText_Story) },
                          Row.m_bIsChecked ? 1 : 0);
            m_State = State::Dialog;
        }

        break;

    case State::Dialog:
        UpdateDialog(Input, DeltaSeconds);
        break;

    case State::Page:
    {
        static constexpr int32_t kPageLines = 11; // in 0x140509560 (read), which has the same page

        if (Input.IsCancelPressed())
        {
            m_State = State::Rows;
            Glide(false);
            ShowBox();
        }
        else if (m_bShowsStory)
        {
            m_Page.GetStory().Move(Input, DeltaSeconds, kPageLines);
        }

        break;
    }

    default:
        break;
    }
}

std::span<const ButtonHelp::Entry> BookWeapons::GetHelp(void) const
{
    if (m_State == State::Dialog)
    {
        return book_help::kDialog;
    }

    return m_State == State::Page ? std::span<const ButtonHelp::Entry>(book_help::kOnlyBack) : BookListTab::GetHelp();
}
