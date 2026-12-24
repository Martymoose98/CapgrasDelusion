#include <algorithm>

#include "game/BookTabs.h"
#include "game/ButtonSigns.h"
#include "game/CItemDatabase.h"
#include "game/GameProgress.h"

/**
 * @file
 * @brief The book's tab for quests: what somebody has asked for, how far it is, and what is wanted.
 */

using tp::tanda::CompositionNode;

using News = GameProgress::News;

/** @brief The kinds of quests in their order. 0x1404FE430, 0x1404FF780 and 0x1405065F0 (read). */
struct QuestKind
{
    int32_t m_NameText;
    int32_t m_EmptyText;
    int32_t m_ExplanationText;
    QuestTable::State m_State; // NotBegun: all that have begun
    const char* m_pIcon;
};

static constexpr QuestKind kQuestKinds[] = {
    { 6200400, 6200800, 6201200, QuestTable::State::Running, "icon_set.quest_01_unclear" },
    { 6200200, 6200600, 6201000, QuestTable::State::NotBegun, nullptr },
    { 6200500, 6200900, 6201300, QuestTable::State::Done, "icon_set.quest_02_clear" },
    { 6202900, 6203100, 6203000, QuestTable::State::Lost, "icon_set.quest_03_pres" },
};

static const char* GetIcon(QuestTable::State State)
{
    const auto Found = std::ranges::find(kQuestKinds, State, &QuestKind::m_State);

    return Found != std::end(kQuestKinds) ? Found->m_pIcon : nullptr;
}

bool BookQuests::Create(void)
{
    if (!CreateLists("menu_quest") || !m_Text.Create(GetTools(), *m_pContent, "detail_txt", "_02"))
    {
        return false;
    }

    if (const CompositionNode* const pTitle = m_pContent->FindComposition("title_item_txt"))
    {
        m_pTitleIcon = GetTools().AttachIcon(*pTitle);
    }

    return true;
}

int32_t BookQuests::GetHeading(bool IsOverKinds) const { return IsOverKinds ? 6200000 : 6200100; }

std::vector<BookRow> BookQuests::MakeKinds(void) const
{
    std::vector<BookRow> Rows;

    for (const QuestKind& Kind : kQuestKinds)
    {
        Rows.push_back({ .m_Number = static_cast<int32_t>(Rows.size()),
                         .m_Name = GetTools().GetText(Kind.m_NameText),
                         .m_pIcon = Kind.m_pIcon != nullptr ? Kind.m_pIcon : GetTools().GetAllIcon() });
    }

    return Rows;
}

std::vector<BookRow> BookQuests::MakeRows(size_t Kind) const
{
    const QuestTable& Quests = QuestTable::GetInstance();
    const QuestKind& Wanted = kQuestKinds[Kind];
    std::vector<BookRow> Rows;

    for (int32_t Number = 0; Number < Quests.GetEnd(); ++Number)
    {
        const QuestTable::State State = Quests.GetState(Number);
        const bool IsAll = Wanted.m_State == QuestTable::State::NotBegun;

        if (State != QuestTable::State::NotBegun && (IsAll || State == Wanted.m_State))
        {
            Rows.push_back({ .m_Number = Number,
                             .m_Name = GetTools().GetText(Quests.Find(Number)->m_TitleText),
                             .m_pIcon = GetIcon(State),
                             .m_bIsNew = GameProgress::GetInstance().IsNew(News::Quest, Number) });
        }
    }

    if (Rows.empty())
    {
        Rows.push_back({ .m_Name = GetTools().GetText(Wanted.m_EmptyText), .m_bIsGrey = true, .m_bIsNothing = true });
    }

    return Rows;
}

void BookQuests::ShowBox(void)
{
    static constexpr int32_t kViewText = 6201900;  // before the name of the quest,
    static constexpr int32_t kQuestText = 6202000; // and behind it
    static constexpr int32_t kShareTitle = 6202100;
    static constexpr int32_t kShareUnit = 6202200;

    const bool IsOverKinds = m_State == State::Kinds;
    BookTools::SetShown(*m_pContent, "collect_txt", IsOverKinds);

    if (const CompositionNode* const pShare = IsOverKinds ? m_pContent->FindComposition("collect_txt") : nullptr)
    {
        GetTools().SetText(*pShare, "title_txt", kShareTitle);
        GetTools().SetText(*pShare, "num_txt", std::to_string(QuestTable::GetInstance().GetDoneShare()));
        GetTools().SetText(*pShare, "per_txt", kShareUnit);
    }

    if (IsOverKinds)
    {
        GetTools().ShowBox(kQuestKinds[m_Kinds.GetCursor()].m_ExplanationText);
    }
    else if (m_State == State::Page || m_Rows.GetRow().m_bIsNothing)
    {
        GetTools().HideBox();
    }
    else
    {
        GetTools().ShowBox(GetTools().GetText(kViewText) + m_Rows.GetRow().m_Name + GetTools().GetText(kQuestText));
    }
}

/** @brief What somebody wants, or why there is nothing to bring. The end of 0x1405260E0 (read). */
void BookQuests::ShowNeeds(const QuestTable::Step& Last, QuestTable::State State) const
{
    static constexpr const char* kElements[] = { "element_txt_01", "element_txt_02", "element_txt_03", "element_txt_04" };
    static constexpr size_t kMostNeeds = 3; // are written, though the older file has room for four
    static constexpr int32_t kDoneText = 6201700;
    static constexpr int32_t kLostText = 6203200;
    static constexpr int32_t kNoneText = 6202800;
    static constexpr int32_t kHeads[] = { 6202500, 6202600, 6202700 };

    const BookTools& Tools = GetTools();
    CompositionNode* const pBox = m_pContent->FindComposition("explanation_b");

    if (pBox == nullptr)
    {
        return;
    }

    if (State != QuestTable::State::Running || Last.m_Needs.empty())
    {
        const int32_t Text = State == QuestTable::State::Done ? kDoneText : State == QuestTable::State::Lost ? kLostText : kNoneText;
        pBox->PlayMarker("norecipe");
        Tools.SetText(*pBox, "norecipe_txt", Text);

        return;
    }

    pBox->PlayMarker("recipe");

    // The last line of the box is for weapons: what they come to.
    for (const char* const pBracket : { "kakko_l_04", "kakko_r_04", "kakko_l_05", "kakko_r_05" })
    {
        BookTools::SetShown(*pBox, pBracket, false);
    }

    if (const CompositionNode* const pHead = pBox->FindComposition("title_txt"))
    {
        Tools.SetText(*pHead, "item_txt", kHeads[0]);
        Tools.SetText(*pHead, "need_num_txt", kHeads[1]);
        Tools.SetText(*pHead, "have_num_txt", kHeads[2]);
    }

    for (size_t Index = 0; Index < std::size(kElements); ++Index)
    {
        const CompositionNode* const pElement = pBox->FindComposition(kElements[Index]);
        const bool IsThere = Index < Last.m_Needs.size() && Index < kMostNeeds;
        const ItemRecord* const pItem = IsThere ? CItemDatabase::GetInstance().Find(Last.m_Needs[Index].m_Item) : nullptr;

        if (pElement == nullptr)
        {
            continue;
        }

        const int32_t Needed = pItem != nullptr ? Last.m_Needs[Index].m_Count : 0;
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

void BookQuests::ShowQuest(int32_t Quest)
{
    static constexpr uint32_t kStepSign = 122; // the picture over each step

    const QuestTable& Quests = QuestTable::GetInstance();
    const std::vector<QuestTable::Step> Steps = Quests.GetSteps(Quest);
    const std::optional<size_t> Last = QuestTable::FindLastStep(Steps);
    std::string Text;

    for (const QuestTable::Step& Step : Steps)
    {
        if (Step.IsDone() && Step.m_Text != QuestStep::kNoText)
        {
            Text += Text.empty() ? "" : "\n\n";
            ButtonSigns::Append(Text, kStepSign);
            Text += "\n" + GetTools().GetText(Step.m_Text);
        }
    }

    const QuestTable::State State = Quests.GetState(Quest);
    m_Text.SetText(Text);
    GetTools().SetHeading(*m_pContent, "title_txt_02", std::string()); // the quest's own line stands there
    GetTools().SetHeading(*m_pContent, "title_item_txt", m_Rows.GetRow().m_Name);
    BookTools::ShowIcon(m_pTitleIcon, GetIcon(State));

    if (Last)
    {
        ShowNeeds(Steps[*Last], State);
    }
}

void BookQuests::Update(const MenuInput& Input, float DeltaSeconds)
{
    static constexpr int32_t kPageLines = 8;

    if (m_State == State::Page)
    {
        if (Input.IsCancelPressed())
        {
            m_State = State::Rows;
            Glide(false);
            RefreshRows();
            ShowBox();
        }
        else
        {
            m_Text.Move(Input, DeltaSeconds, kPageLines);
        }

        return;
    }

    if (UpdateLists(Input, DeltaSeconds))
    {
        const int32_t Quest = m_Rows.GetRow().m_Number;
        GetTools().PlaySe(BookSound::Choose);
        GameProgress::GetInstance().SetNew(News::Quest, Quest, false);
        ShowQuest(Quest);
        m_State = State::Page;
        Glide(true);
        ShowBox();
    }
}

std::span<const ButtonHelp::Entry> BookQuests::GetHelp(void) const
{
    if (m_State != State::Page)
    {
        return BookListTab::GetHelp();
    }

    return m_Text.CanMove() ? std::span<const ButtonHelp::Entry>(book_help::kScroll)
                            : std::span<const ButtonHelp::Entry>(book_help::kOnlyBack);
}
