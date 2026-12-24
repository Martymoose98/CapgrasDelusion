#include "game/BookTabs.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <utility>

#include "game/CItemDatabase.h"
#include "game/GameProgress.h"
#include "game/ItemUse.h"
#include "game/MapInfoWindow.h"

using tp::tanda::CompositionNode;

using News = GameProgress::News;

// ---- Every tab -------------------------------------------------------------------------------------------------------------------

bool BookTab::Attach(const BookTools& Tools, CompositionNode& Page, CompositionNode& Base)
{
    m_pTools = &Tools;
    m_pPage = &Page;
    m_pBase = &Base;
    m_bIsDown = false;

    return Create();
}

bool BookTab::IsGliding(void) const noexcept { return !m_pPage->IsAtMarker("show") && !m_pPage->IsAtMarker("down_show"); }

void BookTab::Glide(bool IsDown)
{
    if (std::exchange(m_bIsDown, IsDown) != IsDown)
    {
        m_pTools->PlaySe(BookSound::PageDown);
        m_pPage->PlayMarker(IsDown ? "down" : "up", true);
        m_pBase->PlayMarker(IsDown ? "down" : "up", true);
    }
}

CompositionNode* BookTab::FindContent(const char* Name) const
{
    CompositionNode* const pContent = m_pPage->FindComposition(Name);

    if (pContent != nullptr)
    {
        pContent->PlayMarker("show");
    }

    return pContent;
}

// ---- Tabs with two lists ---------------------------------------------------------------------------------------------------------

bool BookListTab::CreateLists(const char* Content)
{
    static constexpr const char* kKindList = "category_select_list";
    static constexpr const char* kRowList = "menu_select_scroll_list";
    static constexpr const char* kSuffix = "_01";

    const BookTools& Tools = GetTools();
    m_pContent = FindContent(Content);

    if (m_pContent == nullptr || !m_Kinds.Create(Tools, *m_pContent, kKindList, kSuffix) ||
        !m_Rows.Create(Tools, *m_pContent, kRowList, kSuffix))
    {
        return false;
    }

    Tools.AttachTitleIcon(*m_pContent, "title_txt_icon");

    return true;
}

void BookListTab::Open(void)
{
    m_Kinds.SetRows(MakeKinds());
    ShowKinds();
}

void BookListTab::ShowKinds(void)
{
    m_State = State::Kinds;
    m_Rows.SetVisible(false);
    m_Kinds.SetVisible(true);
    GetTools().SetHeading(*m_pContent, "title_txt_01", GetTools().GetText(GetHeading(true)));
}

void BookListTab::ShowRows(void)
{
    m_State = State::Rows;
    m_Kinds.SetVisible(false);
    m_Rows.SetVisible(true);
    GetTools().SetHeading(*m_pContent, "title_txt_01", GetTools().GetText(GetHeading(false)));
}

void BookListTab::RefreshRows(void) { m_Rows.SetRows(MakeRows(static_cast<size_t>(m_Kinds.GetCursor())), m_Rows.GetCursor()); }

bool BookListTab::UpdateLists(const MenuInput& Input, float DeltaSeconds)
{
    if (m_State == State::Kinds)
    {
        if (m_Kinds.Move(Input, DeltaSeconds))
        {
            ShowBox();
        }

        if (m_Kinds.IsChosen(Input))
        {
            GetTools().PlaySe(BookSound::Choose);
            m_Rows.SetRows(MakeRows(static_cast<size_t>(m_Kinds.GetCursor())));
            ShowRows();
            ShowBox();
        }

        return false;
    }

    if (Input.IsCancelPressed())
    {
        GetTools().PlaySe(BookSound::Back);
        ShowKinds();
        ShowBox();

        return false;
    }

    if (m_Rows.Move(Input, DeltaSeconds))
    {
        ShowBox();
    }

    return m_Rows.IsChosen(Input) && !m_Rows.GetRow().m_bIsNothing;
}

std::span<const ButtonHelp::Entry> BookListTab::GetHelp(void) const
{
    const bool IsNothing = m_State == State::Rows && !m_Rows.IsEmpty() && m_Rows.GetRows().front().m_bIsNothing;

    return IsNothing ? std::span<const ButtonHelp::Entry>(book_help::kEmptyList) : std::span<const ButtonHelp::Entry>(book_help::kList);
}

// ---- Things ----------------------------------------------------------------------------------------------------------------------

/** @brief The kinds of things as the book has them, in their order. 0x1404FBD70, 0x1404FF475 and 0x1405071E5 (read). */
struct ThingKind
{
    int32_t m_NameText;
    int32_t m_EmptyText;
    int32_t m_ExplanationText;
    uint32_t m_Flags; // 0 for all the others together
    const char* m_pIcon;
};

static constexpr ThingKind kThingKinds[] = {
    { 6500200, 6501200, 6501500, 0, nullptr },
    { 6500300, 6502100, 6501600, ItemRecord::Flag_Usable, "icon_set.item_01_drug" },
    { 6500400, 6502200, 6501700, ItemRecord::Flag_Material, "icon_set.item_02_material" },
    { 6500500, 6502300, 6501800, ItemRecord::Flag_Fishing, "icon_set.item_03_fish" },
    { 6500600, 6502400, 6501900, ItemRecord::Flag_Garden, "icon_set.item_04_farm" },
    { 6500700, 6502500, 6502000, ItemRecord::Flag_Key | ItemRecord::Flag_Map, "icon_set.item_05_special" },
};

bool BookThings::Create(void) { return CreateLists("menu_item") && m_Dialog.Create(GetTools(), *m_pContent); }

int32_t BookThings::GetHeading(bool IsOverKinds) const { return IsOverKinds ? 6500000 : 6500100; }

std::vector<BookRow> BookThings::MakeKinds(void) const
{
    std::vector<BookRow> Rows;

    for (const ThingKind& Kind : kThingKinds)
    {
        Rows.push_back({ .m_Number = static_cast<int32_t>(Rows.size()),
                         .m_Name = GetTools().GetText(Kind.m_NameText),
                         .m_pIcon = Kind.m_pIcon != nullptr ? Kind.m_pIcon : GetTools().GetAllIcon() });
    }

    return Rows;
}

/** @brief Those that the player has, by number. */
static void AddThings(const BookTools& Tools, const ThingKind& Kind, std::vector<BookRow>& Rows)
{
    const GameProgress& Progress = GameProgress::GetInstance();

    for (const ItemRecord& Record : CItemDatabase::GetInstance().GetRecords())
    {
        const int32_t Count = Progress.GetItemCount(Record.m_Number);

        if (Count > 0 && (Record.m_Flags & Kind.m_Flags) != 0)
        {
            Rows.push_back({ .m_Number = Record.m_Number,
                             .m_Name = Tools.GetText(Record.m_NameText),
                             .m_Count = Count,
                             .m_Most = Record.GetMostCount(),
                             .m_pIcon = Kind.m_pIcon,
                             .m_bIsNew = Progress.IsNew(News::Item, Record.m_Number) });
        }
    }
}

std::vector<BookRow> BookThings::MakeRows(size_t Kind) const
{
    const ThingKind& Wanted = kThingKinds[Kind];
    std::vector<BookRow> Rows;

    if (Wanted.m_Flags != 0)
    {
        AddThings(GetTools(), Wanted, Rows);
    }
    else
    {
        std::ranges::for_each(kThingKinds, [this, &Rows](const ThingKind& Other) { AddThings(GetTools(), Other, Rows); });
    }

    if (Rows.empty())
    {
        Rows.push_back({ .m_Name = GetTools().GetText(Wanted.m_EmptyText), .m_bIsGrey = true, .m_bIsNothing = true });
    }

    return Rows;
}

void BookThings::ShowBox(void)
{
    static constexpr int32_t kCannotDiscard = 6501400; // when it is shown is inferred

    if (m_State == State::Kinds)
    {
        GetTools().ShowBox(kThingKinds[m_Kinds.GetCursor()].m_ExplanationText);
        return;
    }

    const ItemRecord* const pRecord = !m_Rows.GetRow().m_bIsNothing ? CItemDatabase::GetInstance().Find(m_Rows.GetRow().m_Number) : nullptr;

    if (pRecord == nullptr)
    {
        GetTools().HideBox();
    }
    else if (m_State == State::Dialog && !m_bCanUse && (pRecord->m_Flags & ItemRecord::Flag_Single) != 0)
    {
        GetTools().ShowBox(kCannotDiscard);
    }
    else
    {
        GetTools().ShowBox(pRecord->m_DescriptionText);
    }
}

/** @brief What can be used now can be used or thrown away; the rest only thrown away. 0x1403B5160 (read in part). */
void BookThings::OpenDialog(void)
{
    static constexpr int32_t kUse = 6500800;
    static constexpr int32_t kDiscard = 6500900;

    BookRow& Row = m_Rows.GetRow();
    const ItemRecord* const pRecord = CItemDatabase::GetInstance().Find(Row.m_Number);
    m_bCanUse = pRecord != nullptr && ItemUse::IsUsable(*pRecord);
    std::vector<std::string> Lines;

    if (m_bCanUse)
    {
        Lines.push_back(GetTools().GetText(kUse));
    }

    Lines.push_back(GetTools().GetText(kDiscard));
    GetTools().PlaySe(BookSound::Choose);

    // What is looked at is not new any more, from the moment on that it is chosen.
    GameProgress::GetInstance().SetNew(News::Item, Row.m_Number, false);
    Row.m_bIsNew = false;
    m_Rows.Show();
    m_Dialog.Open(m_Rows.GetPlace(), std::move(Lines), 0);
    m_State = State::Dialog;
    ShowBox();
}

void BookThings::Leave(void)
{
    m_Dialog.Close();
    m_State = State::Rows;
    RefreshRows();
    ShowBox();
}

void BookThings::UpdateDialog(const MenuInput& Input, float DeltaSeconds)
{
    static constexpr int32_t kDiscardInfo = 2287;
    static constexpr int32_t kDiscardAnswers[] = { 6500900, 6502600 };

    if (Input.IsCancelPressed())
    {
        GetTools().PlaySe(BookSound::Back);
        Leave();

        return;
    }

    m_Dialog.Move(Input, DeltaSeconds);
    const int32_t Choice = m_Dialog.FindChoice(Input);
    const int32_t Item = m_Rows.GetRow().m_Number;

    if (Choice < 0)
    {
        return;
    }

    if (m_Dialog.HasCount())
    {
        if (Choice != 0)
        {
            GetTools().PlaySe(BookSound::Back);
            Leave();

            return;
        }

        const int32_t Parameters[] = { Item, m_Dialog.GetCount() };
        GetTools().PlaySe(BookSound::Choose);
        MapInfoWindow::GetInstance().Open(kDiscardInfo, Parameters);
        m_State = State::Asks;

        return;
    }

    if (m_bCanUse && Choice == 0)
    {
        const bool IsUsed = ItemUse::Use(Item);
        GetTools().PlaySe(IsUsed ? BookSound::Choose : BookSound::Refused);

        if (IsUsed)
        {
            Leave();
        }

        return;
    }

    // Keys and the like stay with the player. 0x1403B50A0 and 0x1403B5030 (read).
    const ItemRecord* const pRecord = CItemDatabase::GetInstance().Find(Item);

    if (pRecord == nullptr || (pRecord->m_Flags & ItemRecord::Flag_Single) != 0)
    {
        GetTools().PlaySe(BookSound::Refused);
        Leave();

        return;
    }

    GetTools().PlaySe(BookSound::Choose);
    m_Dialog.OpenCount(GameProgress::GetInstance().GetItemCount(Item),
                       { GetTools().GetText(kDiscardAnswers[0]), GetTools().GetText(kDiscardAnswers[1]) });
}

void BookThings::Update(const MenuInput& Input, float DeltaSeconds)
{
    switch (m_State)
    {
    case State::Kinds:
    case State::Rows:
        if (UpdateLists(Input, DeltaSeconds))
        {
            OpenDialog();
        }

        break;

    case State::Dialog:
        UpdateDialog(Input, DeltaSeconds);
        break;

    case State::Asks:
        if (!MapInfoWindow::GetInstance().IsOpen())
        {
            if (MapInfoWindow::GetInstance().GetLastChoice() == 0)
            {
                GameProgress& Progress = GameProgress::GetInstance();
                const int32_t Item = m_Rows.GetRow().m_Number;
                Progress.SetItemCount(Item, std::max(Progress.GetItemCount(Item) - m_Dialog.GetCount(), 0));
            }

            Leave();
        }

        break;

    default:
        break;
    }
}

std::span<const ButtonHelp::Entry> BookThings::GetHelp(void) const
{
    if (m_State != State::Dialog && m_State != State::Asks)
    {
        return BookListTab::GetHelp();
    }

    return m_Dialog.HasCount() ? std::span<const ButtonHelp::Entry>(book_help::kCount)
                               : std::span<const ButtonHelp::Entry>(book_help::kDialog);
}
