#include "game/WindowTalkWidget.h"

#include <array>
#include <optional>

#include "capgras/Log.h"

using tp::tanda::CompositionNode;
using tp::tanda::NodeBase;
using tp::tanda::TextNode;

static constexpr const char* kFileName = "talk.tanda";
static constexpr const char* kTextComposition = "talk_txt";

/** @brief The four texts of the composition talk_txt, of which a window shows one: the table at 0x140C03A8C (measured). */
static constexpr const char* kTextLayers[] = { "txt_m", "digi_txt_m", "txt_l", "txt_l_w" };

/** @brief What a kind of window is made of. */
struct TalkWindowParts
{
    const char* m_pComposition;
    const char* m_pTextLayer;
};

/** @brief 0x1404EB5E0 (read). Which slot of the object there has which composition is inferred from the order in which it is filled. */
static TalkWindowParts GetParts(TalkWindowKind Kind, bool HasQuestion) noexcept
{
    static constexpr const char* kMiddleText = "txt_m";
    static constexpr const char* kLargeText = "txt_l";

    switch (Kind)
    {
    case TalkWindowKind::Small:
        return { "talk_s", kMiddleText };
    case TalkWindowKind::Large:
        return { "talk_l", kLargeText };
    case TalkWindowKind::Full:
        return { "talk_full", kLargeText };
    case TalkWindowKind::FullWhite:
        return { "talk_full_w", "txt_l_w" };
    case TalkWindowKind::FullPicture:
        return { "talk_full_bg", kLargeText };
    case TalkWindowKind::ShortChoices2:
        return { HasQuestion ? "talk_sel_2_andq" : "talk_sel_2", kMiddleText };
    case TalkWindowKind::Choices3:
    case TalkWindowKind::ShortChoices3:
        return { HasQuestion ? "talk_sel_3_andq" : "talk_sel_3", kMiddleText };
    case TalkWindowKind::Choices4:
    case TalkWindowKind::ShortChoices4:
        return { "talk_sel_4_andq", kMiddleText };
    case TalkWindowKind::Choices5:
    case TalkWindowKind::ShortChoices5:
        return { "talk_sel_5_andq", kMiddleText };
    case TalkWindowKind::Choices6:
    case TalkWindowKind::ShortChoices6:
        return { "talk_sel_6_andq", kMiddleText };
    default:
        return { "talk_m", kMiddleText };
    }
}

static void SetLayerVisible(const CompositionNode& Owner, const char* Layer, bool IsVisible) noexcept
{
    if (NodeBase* const pFound = Owner.Find(Layer))
    {
        pFound->SetVisible(IsVisible);
    }
}

void WindowTalkWidget::SetFiles(const Files& Value, const UiFont& Font) noexcept
{
    m_Files = Value;
    m_Font = Font;
    m_TextStyles = CompositionNode::Create(*m_Files.m_pWindow, kFileName, kTextComposition);
}

/** @brief Fills a place that a composition leaves for one of another file; null when either is missing. */
CompositionNode* WindowTalkWidget::AttachTo(const CompositionNode& Owner, const char* Layer, const tp::res::ResourcePack& Pack,
                                            const char* File, const char* Composition)
{
    CompositionNode* const pPlace = Owner.FindComposition(Layer);
    std::unique_ptr<CompositionNode> New = pPlace != nullptr ? CompositionNode::Create(Pack, File, Composition) : nullptr;
    CompositionNode* const pNew = New.get();

    if (New)
    {
        pPlace->Attach(std::move(New));
    }

    return pNew;
}

// ---- The window ------------------------------------------------------------------------------------------------------------------

void WindowTalkWidget::Open(TalkWindowKind Kind, bool HasQuestion)
{
    if (m_Files.m_pWindow == nullptr)
    {
        return;
    }

    if (Kind == TalkWindowKind::FullPicture)
    {
        capgras::NotBuilt(0x1404E8110, "the picture behind a talk over the whole screen");
    }

    const TalkWindowParts Parts = GetParts(Kind, HasQuestion);
    m_Buttons.clear();
    m_Root = CompositionNode::Create(*m_Files.m_pWindow, kFileName, Parts.m_pComposition);
    m_pTextLayer = Parts.m_pTextLayer;
    m_bShowsWaitIcon = false;

    if (!m_Root)
    {
        return;
    }

    if (const CompositionNode* const pTexts = m_Root->FindComposition(kTextComposition))
    {
        for (const char* const Layer : kTextLayers)
        {
            SetLayerVisible(*pTexts, Layer, Layer == std::string_view(m_pTextLayer));
        }
    }

    for (const char* const Layer : { "wait_icon", "choice_icon", "select_btn_list", "select_btn_l_list" })
    {
        SetLayerVisible(*m_Root, Layer, false);
    }

    m_Root->PlayMarker("open");
}

void WindowTalkWidget::Close(bool IsAtOnce)
{
    if (IsAtOnce)
    {
        m_Buttons.clear();
        m_Root.reset();
    }
    else if (m_Root)
    {
        m_Root->PlayMarker("close");
    }
}

/** @brief 0x1404EADE0 (read at its callers). */
bool WindowTalkWidget::IsReady(void) const noexcept
{
    return !m_Root || m_Root->IsAtMarker("show");
}

void WindowTalkWidget::Update(float DeltaSeconds)
{
    if (!m_Root)
    {
        return;
    }

    m_Root->UpdateTree(DeltaSeconds);

    if (m_Root->IsAtMarker("hide"))
    {
        Close(true);
    }
}

// ---- What is written in it -------------------------------------------------------------------------------------------------------

void WindowTalkWidget::SetTalker(const std::string& Name) const
{
    const CompositionNode* const pPlate = m_Root ? m_Root->FindComposition("name") : nullptr;

    if (pPlate != nullptr)
    {
        SetLayerVisible(*m_Root, "name", !Name.empty());
        m_Font.SetText(*pPlate, "name_txt", Name);
    }
}

void WindowTalkWidget::SetText(const std::string& Text) const
{
    const CompositionNode* const pTexts = m_Root ? m_Root->FindComposition(kTextComposition) : nullptr;

    if (pTexts != nullptr && !m_Font.SetText(*pTexts, m_pTextLayer, Text))
    {
        capgras::Log("a talk has no place for its text, or no font");
    }
}

std::vector<std::string> WindowTalkWidget::BreakText(TalkWindowKind Kind, const std::string& Text) const
{
    const char* const Layer = GetParts(Kind, true).m_pTextLayer;
    const auto* const pText = m_TextStyles ? dynamic_cast<const TextNode*>(m_TextStyles->Find(Layer)) : nullptr;

    if (pText == nullptr || m_Font.m_pFont == nullptr)
    {
        return { Text };
    }

    std::vector<std::string> Lines;

    for (const std::string_view Line : pText->BreakText(Text, *m_Font.m_pFont, m_Font.GetLineBreak()))
    {
        Lines.emplace_back(Line);
    }

    return Lines;
}

/** @brief 0x1404EA9F0 (read). */
void WindowTalkWidget::SetWaitIcon(bool IsShown)
{
    CompositionNode* const pIcon = m_Root ? m_Root->FindComposition("wait_icon") : nullptr;

    if (pIcon == nullptr || IsShown == m_bShowsWaitIcon)
    {
        return;
    }

    m_bShowsWaitIcon = IsShown;
    pIcon->SetVisible(true);
    pIcon->PlayMarker(IsShown ? "open" : "close", true);
}

// ---- Choices ---------------------------------------------------------------------------------------------------------------------

/** @brief 0x1404E9900 (read in part): the list comes from a file of its own and has a button for each of six. */
void WindowTalkWidget::SetChoices(const std::vector<TalkChoice>& Choices)
{
    m_Buttons.clear();
    m_Marked = -1;

    if (!m_Root)
    {
        return;
    }

    // The full windows have a list of their own, with bigger letters.
    const bool IsLarge = m_Root->FindComposition("select_btn_l_list") != nullptr;
    const char* const ListName = IsLarge ? "select_btn_l_list" : "select_btn_list";
    CompositionNode* const pPlace = m_Root->FindComposition(ListName);

    if (pPlace != nullptr)
    {
        pPlace->SetVisible(!Choices.empty());
    }

    SetLayerVisible(*m_Root, "choice_icon", !Choices.empty());

    if (Choices.empty())
    {
        return;
    }

    const CompositionNode* const pList = AttachTo(*m_Root, ListName, *m_Files.m_pSelect, "select.tanda", ListName);

    if (pList == nullptr)
    {
        capgras::Log("a talk has no place for its choices: the script has not asked for a window with one");
        return;
    }

    static constexpr size_t kButtonCount = 6;

    for (size_t Index = 0; Index < kButtonCount; ++Index)
    {
        const std::string Name = std::string(IsLarge ? "menu_btn_l_0" : "menu_btn_0") + std::to_string(Index + 1);
        CompositionNode* const pButton = pList->FindComposition(Name.c_str());

        if (pButton == nullptr || Index >= Choices.size())
        {
            SetLayerVisible(*pList, Name.c_str(), false);
            continue;
        }

        CompositionNode* const pLine = AttachTo(*pButton, IsLarge ? "line_l" : "line", *m_Files.m_pLine, "line.tanda",
                                                IsLarge ? "talk_line_l" : "talk_line");

        if (pLine != nullptr)
        {
            pLine->PlayMarker("hide");
        }

        m_Font.SetText(*pButton, "btn_txt", Choices[Index].m_Text);
        m_Buttons.push_back({ pButton, pLine });
    }

    ShowArrows();
}

/** @brief The sign that something is to be chosen. */
void WindowTalkWidget::ShowArrows(void) const
{
    CompositionNode* const pIcon = m_Root->FindComposition("choice_icon");

    if (pIcon == nullptr)
    {
        return;
    }

    for (const char* const Name : { "arrow_outline_up", "arrow_outline_down" })
    {
        const CompositionNode* const pArrow = AttachTo(*pIcon, Name, *m_Files.m_pArrow, "arrow.tanda", Name);
        CompositionNode* const pMoves = pArrow != nullptr ? pArrow->FindComposition("arrow_outline_u_move") : nullptr;
        CompositionNode* const pPressed = pMoves != nullptr ? pMoves->FindComposition("arrow_outline_u_select") : nullptr;

        // Without a marker they would run through all their pictures for ever, the one for a press of the button too (inferred).
        if (pPressed != nullptr)
        {
            pMoves->PlayMarker("open", true);
            pPressed->PlayMarker("show", true);
        }
    }

    pIcon->PlayMarker("open", true);
}

/** @brief The line comes with its animation and goes at once, as the mark of the information windows does (inferred). */
void WindowTalkWidget::SetMarked(int32_t Choice) noexcept
{
    const auto GetLine = [this](int32_t Index)
    { return Index >= 0 && static_cast<size_t>(Index) < m_Buttons.size() ? m_Buttons[static_cast<size_t>(Index)].m_pLine : nullptr; };

    // Dark on the white line. Retail has a colour for the marked text (0x1404EE410, read); which one is inferred from the line's.
    static constexpr std::array<float, 3> kOnLine = { 0.0f, 0.0f, 0.0f };

    const auto SetColor = [this](int32_t Index, const std::optional<std::array<float, 3>>& Color)
    {
        if (auto* const pText = dynamic_cast<TextNode*>(m_Buttons[static_cast<size_t>(Index)].m_pNode->Find("btn_txt")))
        {
            pText->SetColor(Color);
        }
    };

    if (CompositionNode* const pOld = GetLine(m_Marked))
    {
        pOld->PlayMarker("hide");
        SetColor(m_Marked, std::nullopt);
    }

    if (CompositionNode* const pNew = GetLine(Choice))
    {
        pNew->PlayMarker("open");
        SetColor(Choice, kOnLine);
    }

    m_Marked = Choice;
}

int32_t WindowTalkWidget::FindChoiceAt(float X, float Y) const noexcept
{
    if (!m_Root)
    {
        return -1;
    }

    const tp::tanda::Vector2 Canvas = m_Root->GetSize();

    for (size_t Index = 0; Index < m_Buttons.size(); ++Index)
    {
        if (m_Buttons[Index].m_pNode->Contains({ X * Canvas.m_X, Y * Canvas.m_Y }))
        {
            return static_cast<int32_t>(Index);
        }
    }

    return -1;
}
