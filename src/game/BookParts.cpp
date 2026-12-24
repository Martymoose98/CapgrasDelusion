#include "game/BookParts.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

#include "game/MenuParts.h"
#include "game/TaskSound.h"
#include "game/TextTags.h"
#include "libtp/fnd/Hash.h"

using tp::tanda::CompositionNode;
using tp::tanda::NodeBase;
using tp::tanda::Vector2;

static constexpr Vector2 kCanvasSize = { 1920.0f, 1080.0f };
static constexpr size_t kNameSize = 32;

/** @brief How far the rows of all lists and the lines of all texts of the book are apart (measured in its file). */
static constexpr float kRowHeight = 58.0f;

const BookLook BookLook::kPaper = { .m_TextLayer = "txt",
                                    .m_LineLayer = "decision_line",
                                    .m_Line = menu_parts::kMenuLine,
                                    .m_UpLayer = "arrow_black_up",
                                    .m_DownLayer = "arrow_black_down",
                                    .m_Up = menu_parts::kBlackArrowUp,
                                    .m_Down = menu_parts::kBlackArrowDown,
                                    .m_RowMarker = "show",
                                    .m_OtherBarBase = nullptr };

const BookLook BookLook::kDark = { .m_TextLayer = "txt_01",
                                   .m_LineLayer = "decision_talk_line",
                                   .m_Line = menu_parts::kTalkLine,
                                   .m_UpLayer = "arrow_outline_up",
                                   .m_DownLayer = "arrow_outline_down",
                                   .m_Up = menu_parts::kArrowUp,
                                   .m_Down = menu_parts::kArrowDown,
                                   .m_RowMarker = "system",
                                   .m_OtherBarBase = "base" };

static bool IsUnder(const CompositionNode* pNode, float X, float Y)
{
    return pNode != nullptr && pNode->IsDrawn() && pNode->Contains({ X * kCanvasSize.m_X, Y * kCanvasSize.m_Y });
}

/** @brief One of several layers with a number behind their names: "menu_select_txt_01". */
static CompositionNode* FindNumbered(const CompositionNode& Owner, const char* Name, size_t Index)
{
    char Full[kNameSize];
    snprintf(Full, sizeof(Full), "%s_%02zu", Name, Index + 1);

    return Owner.FindComposition(Full);
}

// ---- Tools -----------------------------------------------------------------------------------------------------------------------

std::string BookTools::GetText(int32_t Number) const { return ExpandTextTags(m_pTexts->Get(Number)); }

void BookTools::SetText(const CompositionNode& Owner, const char* Layer, const std::string& Text) const
{
    m_pFont->SetText(Owner, Layer, Text);
}

void BookTools::SetGrey(const CompositionNode& Owner, const char* Layer, bool IsGrey) const
{
    if (auto* const pText = dynamic_cast<tp::tanda::TextNode*>(Owner.Find(Layer)))
    {
        const bool HasGrey = IsGrey && m_Grey;
        pText->SetColor(HasGrey ? std::optional(m_Grey->m_Letters) : std::nullopt,
                        HasGrey ? std::optional(m_Grey->m_Shadow) : std::nullopt);
    }
}

void BookTools::SetHeading(const CompositionNode& Owner, const char* Layer, const std::string& Text) const
{
    if (const CompositionNode* const pHeading = Owner.FindComposition(Layer))
    {
        SetText(*pHeading, "txt", Text);
    }
}

void BookTools::SetShown(const CompositionNode& Owner, const char* Layer, bool IsShown)
{
    if (NodeBase* const pNode = Owner.Find(Layer))
    {
        pNode->SetVisible(IsShown);
    }
}

CompositionNode* BookTools::AttachIcon(const CompositionNode& Owner) const
{
    CompositionNode* const pIcon = menu_parts::Attach(Owner, "menu_icon", *m_pIcon, menu_parts::kIcon);

    if (pIcon != nullptr)
    {
        pIcon->PlayMarker("select_show");
        pIcon->SetVisible(false);
    }

    return pIcon;
}

/** @brief 0x14044CB00 and its neighbours (read): a name of the file's own table gives the layer another picture. */
void BookTools::ShowIcon(CompositionNode* pIcon, const char* Name)
{
    auto* const pLayer = pIcon != nullptr ? dynamic_cast<tp::tanda::SpriteNode*>(pIcon->Find("icon_img")) : nullptr;

    if (pLayer == nullptr)
    {
        return;
    }

    const tp::tanda::TextPictures::Picture Found =
        Name != nullptr ? tp::tanda::FindCommonPicture(tp::fnd::HashText(Name)) : tp::tanda::TextPictures::Picture();
    pIcon->SetVisible(Found.m_pSprite != nullptr);

    if (Found.m_pSprite != nullptr)
    {
        pLayer->SetPicture(Found);
    }
}

const char* BookTools::GetAllIcon(void) const
{
    static constexpr const char* kIcons[] = { "icon_set.all",      "icon_set.all_02en", "icon_set.all_03fr",
                                              "icon_set.all_04de", "icon_set.all_05it", "icon_set.all_06es",
                                              "icon_set.all_08cs", "icon_set.all_09ct", "icon_set.all_10ha" };
    const size_t Index = static_cast<size_t>(m_pFont->m_Language) - static_cast<size_t>(TextLanguage::Japanese);

    return kIcons[std::min(Index, std::size(kIcons) - 1)];
}

void BookTools::AttachTitleIcon(const CompositionNode& Owner, const char* Layer) const
{
    if (CompositionNode* const pIcon = menu_parts::Attach(Owner, Layer, *m_pTitleIcon, menu_parts::kTitleIcon))
    {
        pIcon->PlayMarker("active");
    }
}

void BookTools::PlaySe(BookSound Sound) const { TaskSound::GetInstance().PlaySe(static_cast<uint32_t>(Sound)); }

static constexpr const char* kBoxLines[] = { "txt_01", "txt_02", "txt_03" };

void BookTools::ShowBox(const std::string& Text) const
{
    for (const char* const pLine : kBoxLines)
    {
        SetShown(*m_pBox, pLine, false);
    }

    SetShown(*m_pBox, "explanation_txt", true);
    SetText(*m_pBox, "explanation_txt", Text);

    if (!m_pBox->IsAtMarker("show"))
    {
        m_pBox->PlayMarker("open");
    }
}

void BookTools::ShowBox(std::span<const Compared> Lines) const
{
    SetShown(*m_pBox, "explanation_txt", false);

    for (size_t Index = 0; Index < std::size(kBoxLines); ++Index)
    {
        CompositionNode* const pLine = m_pBox->FindComposition(kBoxLines[Index]);

        if (pLine == nullptr)
        {
            continue;
        }

        pLine->SetVisible(Index < Lines.size());

        if (Index < Lines.size())
        {
            static constexpr int32_t kArrow = 6303600;

            const Compared& What = Lines[Index];
            const bool HasAfter = !What.m_After.empty();
            SetText(*pLine, "title_txt", What.m_Title);
            SetText(*pLine, "info_txt_01", HasAfter ? What.m_Before : std::string());
            SetText(*pLine, "arrow_txt", HasAfter ? GetText(kArrow) : std::string());
            SetText(*pLine, "info_txt_02", What.m_After);
            SetText(*pLine, "fish_txt", HasAfter ? std::string() : What.m_Before);
        }
    }

    if (!m_pBox->IsAtMarker("show"))
    {
        m_pBox->PlayMarker("open");
    }
}

void BookTools::HideBox(void) const
{
    if (!m_pBox->IsAtMarker("hide"))
    {
        m_pBox->PlayMarker("close");
    }
}

// ---- What is beside a list or a text ---------------------------------------------------------------------------------------------

/** @brief The names of the bar on a page, with a number behind them if the page has two. */
static constexpr const char* kBar = "scroll_bar";
static constexpr const char* kBarEnds[] = { "scroll_top", "scroll_bottom" };

static void AttachArrows(const BookTools& Tools, const CompositionNode& Content, const std::string& Suffix)
{
    menu_parts::Attach(Content, (Tools.m_pLook->m_UpLayer + Suffix).c_str(), *Tools.m_pArrow, Tools.m_pLook->m_Up);
    menu_parts::Attach(Content, (Tools.m_pLook->m_DownLayer + Suffix).c_str(), *Tools.m_pArrow, Tools.m_pLook->m_Down);
}

/**
 * @brief Arrows and bar, only beside what has more lines than are seen. The bar is as long as the share of them (0x140467A20, read): the
 * time of its composition says how far down its end is. How far down it begins is inferred, as in the options.
 */
static void ShowScrollBar(const BookLook& Look, const CompositionNode& Content, const std::string& Suffix, int32_t First, int32_t Seen,
                          int32_t Count, bool IsShown)
{
    const bool HasMore = IsShown && Count > Seen;
    BookTools::SetShown(Content, (Look.m_UpLayer + Suffix).c_str(), HasMore && First > 0);
    BookTools::SetShown(Content, (Look.m_DownLayer + Suffix).c_str(), HasMore && First + Seen < Count);

    for (const char* const pEnd : kBarEnds)
    {
        BookTools::SetShown(Content, (pEnd + Suffix).c_str(), HasMore);
    }

    CompositionNode* const pBar = Content.FindComposition((kBar + Suffix).c_str());

    if (pBar == nullptr)
    {
        return;
    }

    pBar->SetVisible(HasMore);

    if (Look.m_OtherBarBase != nullptr)
    {
        BookTools::SetShown(*pBar, Look.m_OtherBarBase, false);
    }

    if (HasMore)
    {
        const auto Whole = static_cast<float>(Count);
        pBar->SetTimeShare(static_cast<float>(Seen) / Whole);

        if (NodeBase* const pMoved = pBar->Find("bar"))
        {
            pMoved->SetOffset({ 0.0f, pBar->GetSize().m_Y * static_cast<float>(First) / Whole });
        }
    }
}

/** @brief The lowest edge of what is seen of a composition, in its own coordinates; its own height if nothing is cut off. */
static float GetSeenHeight(const CompositionNode& Node)
{
    const std::vector<Vector2> Mask = Node.GetMask();
    const auto Lowest = std::ranges::max_element(Mask, {}, &Vector2::m_Y);

    return Lowest != Mask.end() ? Lowest->m_Y : Node.GetSize().m_Y;
}

/** @brief One step up or down with the keys, more with the wheel and the triggers of a pad. In 0x14050AC90 and 0x140509560 (read). */
static int32_t FindScrollStep(MenuRepeat& Steps, const MenuInput& Input, float DeltaSeconds, int32_t PageLines)
{
    static constexpr int32_t kWheelLines = 3;

    if (const int32_t Step = Steps.FindStep(Input.GetUp(), Input.GetDown(), DeltaSeconds); Step != 0)
    {
        return Step;
    }

    if (((Input.m_PadLeftTrigger | Input.m_PadRightTrigger) & BUTTON_PRESSED) != 0)
    {
        return (Input.m_PadLeftTrigger & BUTTON_PRESSED) != 0 ? -PageLines : PageLines;
    }

    return Input.m_Wheel != 0 ? (Input.m_Wheel > 0 ? -kWheelLines : kWheelLines) : 0;
}

// ---- Lists -----------------------------------------------------------------------------------------------------------------------

bool BookList::Create(const BookTools& Tools, const CompositionNode& Content, const char* Layer, const char* Suffix)
{
    m_pTools = &Tools;
    m_pContent = &Content;
    m_Suffix = Suffix;
    m_pNode = Content.FindComposition(Layer);

    if (m_pNode == nullptr)
    {
        return false;
    }

    m_pNode->PlayMarker("show");
    AttachArrows(Tools, Content, m_Suffix);

    // Half a row more or less does not matter: the edges of the pages lie between two rows.
    m_Seen = std::clamp(static_cast<int32_t>(std::lround(GetSeenHeight(*m_pNode) / kRowHeight)), 1, static_cast<int32_t>(kRowsInFile));

    for (size_t Index = 0; Index < kRowsInFile; ++Index)
    {
        CompositionNode* const pRow = FindNumbered(*m_pNode, "menu_select_txt", Index);

        if (pRow == nullptr)
        {
            return false;
        }

        const BookLook& Look = *Tools.m_pLook;
        m_Places[Index] = { pRow, menu_parts::Attach(*pRow, Look.m_LineLayer, *Tools.m_pLine, Look.m_Line), Tools.AttachIcon(*pRow) };
        pRow->PlayMarker(Look.m_RowMarker);
        BookTools::SetShown(*pRow, "txt_mask", false); // for the letters that go one by one

        if (CompositionNode* const pCheck = menu_parts::Attach(*pRow, "check_icon", *Tools.m_pCheck, menu_parts::kCheck))
        {
            pCheck->PlayMarker("show");
        }

        if (CompositionNode* const pNew = menu_parts::Attach(*pRow, "new_icon", *Tools.m_pNew, menu_parts::kNew))
        {
            pNew->PlayMarker("show");
        }
    }

    return true;
}

int32_t BookList::FindFirst(int32_t First, int32_t Cursor, int32_t Seen, int32_t Count) noexcept
{
    const int32_t Lowest = std::max(Cursor - Seen + 1, 0);
    const int32_t Last = std::max(Count - Seen, 0);

    return std::min(std::clamp(First, Lowest, std::max(Cursor, Lowest)), std::max(Last, Lowest));
}

void BookList::SetRows(std::vector<BookRow> Rows, int32_t Cursor)
{
    m_Rows = std::move(Rows);
    const auto Count = static_cast<int32_t>(m_Rows.size());
    m_Cursor = std::clamp(Cursor, 0, std::max(Count - 1, 0));
    m_First = FindFirst(m_First, m_Cursor, m_Seen, Count);
    m_Steps.Reset();
    Show();
}

void BookList::SetVisible(bool IsVisible)
{
    m_bIsVisible = IsVisible;
    m_pNode->SetVisible(IsVisible);
    ShowBar();
}

void BookList::SetMarked(bool IsMarked)
{
    m_bIsMarked = IsMarked;
    Show();
}

void BookList::ShowBar(void) const
{
    ShowScrollBar(*m_pTools->m_pLook, *m_pContent, m_Suffix, m_First, m_Seen, static_cast<int32_t>(m_Rows.size()), m_bIsVisible);
}

/** @brief 0x1404FF379 for things, 0x1404FFD45 for weapons, 0x1404FF780 for quests (read). */
void BookList::ShowRow(const Row& Place, const BookRow& What, bool IsMarked) const
{
    CompositionNode& Node = *Place.m_pNode;
    m_pTools->SetText(Node, m_pTools->m_pLook->m_TextLayer, What.m_Name);
    m_pTools->SetGrey(Node, m_pTools->m_pLook->m_TextLayer, What.m_bIsGrey);
    m_pTools->SetText(Node, "txt_02", What.m_Right);
    m_pTools->SetText(Node, "num", What.m_Count ? std::to_string(*What.m_Count) : std::string());
    m_pTools->SetText(Node, "num_02", What.m_Most ? std::to_string(*What.m_Most) : std::string());
    BookTools::SetShown(Node, "slash", What.m_Most.has_value());
    m_pTools->m_pFont->SetOwnText(Node, "slash");
    BookTools::SetShown(Node, "check_icon", What.m_bIsChecked);
    BookTools::SetShown(Node, "new_icon", What.m_bIsNew);
    BookTools::ShowIcon(Place.m_pIcon, What.m_pIcon);

    if (Place.m_pLine != nullptr)
    {
        Place.m_pLine->PlayMarker(IsMarked ? "open" : "hide");
    }
}

void BookList::Show(void)
{
    for (size_t Index = 0; Index < kRowsInFile; ++Index)
    {
        const Row& Place = m_Places[Index];
        const size_t Number = static_cast<size_t>(m_First) + Index;
        const bool IsThere = Index < static_cast<size_t>(m_Seen) && Number < m_Rows.size();
        Place.m_pNode->SetVisible(IsThere);

        if (IsThere)
        {
            ShowRow(Place, m_Rows[Number], m_bIsMarked && static_cast<int32_t>(Number) == m_Cursor);
        }
    }

    ShowBar();
}

int32_t BookList::FindRowAt(float X, float Y) const
{
    for (int32_t Index = 0; Index < m_Seen && m_First + Index < static_cast<int32_t>(m_Rows.size()); ++Index)
    {
        if (IsUnder(m_Places[static_cast<size_t>(Index)].m_pNode, X, Y))
        {
            return m_First + Index;
        }
    }

    return -1;
}

bool BookList::Move(const MenuInput& Input, float DeltaSeconds)
{
    const auto Count = static_cast<int32_t>(m_Rows.size());

    if (Count == 0)
    {
        return false;
    }

    const int32_t Before = m_Cursor;
    const int32_t Step = m_Steps.FindStep(Input.GetUp(), Input.GetDown(), DeltaSeconds);

    if (Step != 0)
    {
        m_Cursor = (m_Cursor + Step + Count) % Count;
    }
    else if (Input.m_Wheel != 0)
    {
        m_Cursor = std::clamp(m_Cursor + (Input.m_Wheel > 0 ? -1 : 1), 0, Count - 1);
    }
    else if (Input.m_bHasMouseMoved)
    {
        const int32_t Pointed = FindRowAt(Input.m_MouseX, Input.m_MouseY);
        m_Cursor = Pointed >= 0 ? Pointed : m_Cursor;
    }

    if (m_Cursor == Before)
    {
        return false;
    }

    m_First = FindFirst(m_First, m_Cursor, m_Seen, Count);
    m_pTools->PlaySe(BookSound::Step);
    Show();

    return true;
}

bool BookList::IsChosen(const MenuInput& Input) const
{
    return !m_Rows.empty() && (Input.IsDecidePressed() || (Input.IsClicked() && FindRowAt(Input.m_MouseX, Input.m_MouseY) == m_Cursor));
}

// ---- Dialogues -------------------------------------------------------------------------------------------------------------------

BookDialog::Plate BookDialog::CreatePlate(const CompositionNode& Owner, const char* Layer, size_t Lines) const
{
    Plate New;
    New.m_pNode = Owner.FindComposition(Layer);

    for (size_t Line = 0; New.m_pNode != nullptr && Line < Lines; ++Line)
    {
        CompositionNode* const pLine = FindNumbered(*New.m_pNode, "dialog_select_txt", Line);
        New.m_Lines[Line] = pLine;

        if (pLine != nullptr)
        {
            pLine->PlayMarker("normal");
            New.m_Marks[Line] = menu_parts::Attach(*pLine, "decision_mark", *m_pTools->m_pMark, menu_parts::kMark);
        }
    }

    return New;
}

bool BookDialog::Create(const BookTools& Tools, const CompositionNode& Content)
{
    static constexpr const char* kPlates[kMostLines] = { "select1_1line", "select1_2line", "select1_3line" };
    static constexpr size_t kAnswers = 2;

    m_pTools = &Tools;
    m_Places.clear();

    while (CompositionNode* const pNode = FindNumbered(Content, "dialog_select_list", m_Places.size()))
    {
        Place New;
        New.m_pNode = pNode;

        for (size_t Index = 0; Index < std::size(kPlates); ++Index)
        {
            New.m_Actions[Index] = CreatePlate(*pNode, kPlates[Index], Index + 1);
        }

        New.m_Answers = CreatePlate(*pNode, "select3_2line", kAnswers);
        New.m_pCount = pNode->FindComposition("dialog_num");

        if (New.m_pCount != nullptr)
        {
            menu_parts::Attach(*New.m_pCount, "arrow_black_left", *Tools.m_pArrow, menu_parts::kBlackArrowLeft);
            menu_parts::Attach(*New.m_pCount, "arrow_black_right", *Tools.m_pArrow, menu_parts::kBlackArrowRight);
        }

        pNode->PlayMarker("hide");
        m_Places.push_back(New);
    }

    return !m_Places.empty();
}

const BookDialog::Plate& BookDialog::GetPlate(void) const noexcept
{
    const Place& Here = m_Places[static_cast<size_t>(m_Place)];

    return m_bHasCount ? Here.m_Answers : Here.m_Actions[std::clamp<size_t>(m_Lines.size(), 1, kMostLines) - 1];
}

void BookDialog::Open(int32_t Place, std::vector<std::string> Lines, size_t Marked)
{
    if (Lines.empty() || Place < 0 || static_cast<size_t>(Place) >= m_Places.size())
    {
        return;
    }

    m_Place = Place;
    m_Lines = std::move(Lines);
    m_Marked = Marked;
    m_bHasCount = false;
    m_Steps.Reset();

    for (const Plate& One : m_Places[static_cast<size_t>(Place)].m_Actions)
    {
        if (One.m_pNode != nullptr)
        {
            One.m_pNode->SetVisible(&One == &GetPlate());
        }
    }

    Write();
    m_Places[static_cast<size_t>(Place)].m_pNode->PlayMarker("open1", true);
}

void BookDialog::OpenCount(int32_t Most, std::vector<std::string> Answers)
{
    m_bHasCount = true;
    m_Lines = std::move(Answers);
    m_Marked = 0;
    m_Count = 1;
    m_Most = std::max(Most, 1);
    m_Steps.Reset();
    m_CountSteps.Reset();
    Write();
    m_Places[static_cast<size_t>(m_Place)].m_pNode->PlayMarker("open2");
}

void BookDialog::Close(void)
{
    if (IsOpen())
    {
        m_Places[static_cast<size_t>(m_Place)].m_pNode->PlayMarker("close1");
        m_Place = -1;
    }
}

void BookDialog::Write(void) const
{
    const Plate& Shown = GetPlate();

    for (size_t Line = 0; Line < m_Lines.size() && Line < kMostLines; ++Line)
    {
        if (Shown.m_Lines[Line] != nullptr)
        {
            m_pTools->SetText(*Shown.m_Lines[Line], "txt", m_Lines[Line]);
        }

        if (Shown.m_Marks[Line] != nullptr)
        {
            Shown.m_Marks[Line]->PlayMarker(Line == m_Marked ? "open" : "hide");
        }
    }

    const CompositionNode* const pCount = m_bHasCount ? m_Places[static_cast<size_t>(m_Place)].m_pCount : nullptr;

    if (pCount != nullptr)
    {
        m_pTools->SetText(*pCount, "num_01", std::to_string(m_Count));
        m_pTools->SetText(*pCount, "num_02", std::to_string(m_Most));
    }
}

int32_t BookDialog::FindLineAt(float X, float Y) const
{
    const Plate& Shown = GetPlate();

    for (size_t Line = 0; Line < m_Lines.size() && Line < kMostLines; ++Line)
    {
        if (IsUnder(Shown.m_Lines[Line], X, Y))
        {
            return static_cast<int32_t>(Line);
        }
    }

    return -1;
}

/** @brief The places beside the number lie over each other in the middle; the arrow itself decides. */
int32_t BookDialog::FindCountStepAt(float X, float Y) const
{
    const CompositionNode* const pCount = m_bHasCount ? m_Places[static_cast<size_t>(m_Place)].m_pCount : nullptr;

    if (pCount == nullptr)
    {
        return 0;
    }

    return IsUnder(pCount->FindComposition("arrow_black_left"), X, Y)    ? -1
           : IsUnder(pCount->FindComposition("arrow_black_right"), X, Y) ? 1
                                                                         : 0;
}

void BookDialog::Move(const MenuInput& Input, float DeltaSeconds)
{
    if (!IsOpen())
    {
        return;
    }

    if (m_bHasCount)
    {
        const int32_t Clicked = Input.IsClicked() ? FindCountStepAt(Input.m_MouseX, Input.m_MouseY) : 0;
        const int32_t More = Clicked != 0 ? Clicked : m_CountSteps.FindStep(Input.GetLeft(), Input.GetRight(), DeltaSeconds);

        if (More != 0)
        {
            // One less than one is all of them, and one more than all is one.
            const int32_t Count = m_Count + More;
            m_Count = Count < 1 ? m_Most : Count > m_Most ? 1 : Count;
            m_pTools->PlaySe(BookSound::Count);
            Write();
        }
    }

    const auto Count = static_cast<int32_t>(m_Lines.size());
    const int32_t Step = m_Steps.FindStep(Input.GetUp(), Input.GetDown(), DeltaSeconds);
    const int32_t Pointed = Step == 0 && Input.m_bHasMouseMoved ? FindLineAt(Input.m_MouseX, Input.m_MouseY) : -1;
    const int32_t Wanted = Pointed >= 0 ? Pointed : (static_cast<int32_t>(m_Marked) + Step + Count) % Count;

    if (static_cast<size_t>(Wanted) != m_Marked)
    {
        m_Marked = static_cast<size_t>(Wanted);
        m_pTools->PlaySe(BookSound::Step);
        Write();
    }
}

int32_t BookDialog::FindChoice(const MenuInput& Input) const
{
    if (!IsOpen())
    {
        return -1;
    }

    const auto Marked = static_cast<int32_t>(m_Marked);
    const bool IsDecided = Input.IsDecidePressed() || (Input.IsClicked() && FindLineAt(Input.m_MouseX, Input.m_MouseY) == Marked);

    return IsDecided ? Marked : -1;
}

// ---- Long texts ------------------------------------------------------------------------------------------------------------------

bool BookText::Create(const BookTools& Tools, const CompositionNode& Content, const char* Layer, const char* Suffix)
{
    m_pTools = &Tools;
    m_pContent = &Content;
    m_Suffix = Suffix;
    m_pNode = Content.FindComposition(Layer);
    m_pText = m_pNode != nullptr ? dynamic_cast<tp::tanda::TextNode*>(m_pNode->Find("txt")) : nullptr;

    if (m_pText == nullptr)
    {
        return false;
    }

    m_pNode->PlayMarker("show");
    AttachArrows(Tools, Content, m_Suffix);
    m_LineHeight = kRowHeight;
    m_Seen = std::max(static_cast<int32_t>(GetSeenHeight(*m_pNode) / m_LineHeight), 1);
    SetText(std::string());

    return true;
}

void BookText::SetText(const std::string& Text)
{
    const UiFont& Font = *m_pTools->m_pFont;
    std::string Broken;
    m_Lines = 0;
    m_First = 0;
    m_Steps.Reset();

    if (Font.m_pFont != nullptr)
    {
        for (const std::string_view Line : m_pText->BreakText(Text, *Font.m_pFont, Font.GetLineBreak()))
        {
            Broken += (m_Lines > 0 ? "\n" : "") + std::string(Line);
            ++m_Lines;
        }
    }

    m_pTools->SetText(*m_pNode, "txt", Broken);
    m_LastFirst = std::max(m_Lines - m_Seen, 0);
    Show();
}

void BookText::Show(void) const
{
    m_pText->SetOffset({ 0.0f, -m_LineHeight * static_cast<float>(m_First) });
    ShowScrollBar(*m_pTools->m_pLook, *m_pContent, m_Suffix, m_First, m_Seen, m_Lines, true);
}

void BookText::Move(const MenuInput& Input, float DeltaSeconds, int32_t PageLines)
{
    const int32_t Wanted = std::clamp(m_First + FindScrollStep(m_Steps, Input, DeltaSeconds, PageLines), 0, m_LastFirst);

    if (Wanted != m_First)
    {
        m_First = Wanted;
        Show();
    }
}
