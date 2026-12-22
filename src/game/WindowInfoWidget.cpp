#include "game/WindowInfoWidget.h"

#include <algorithm>
#include <iterator>

#include "capgras/Log.h"

using tp::tanda::CompositionNode;
using tp::tanda::NodeBase;
using tp::tanda::TextNode;

static constexpr int32_t kFewestLines = 2; // 0x1404606B0
static constexpr int32_t kMostLines = 7;

static constexpr const char* kButtonLayers[] = { "select_yesno_01", "select_yesno_02" };

/** @brief The layers a window has and this one does not show: 0x14045BF40 and 0x14045E120 (read). */
static constexpr const char* kHiddenLayers[] = { "info_icon", "wait_icon", "info_txt_b", "select_yesno_list", "select_yesno_list_center" };

static void SetLayerVisible(const CompositionNode& Owner, const char* Layer, bool IsVisible)
{
    if (NodeBase* Found = Owner.Find(Layer))
    {
        Found->SetVisible(IsVisible);
    }
}

void WindowInfoWidget::SetText(CompositionNode& Owner, const char* Layer, const std::string& Text) const
{
    auto* Node = dynamic_cast<TextNode*>(Owner.Find(Layer));

    if (Node == nullptr || m_Files.m_pFont == nullptr)
    {
        capgras::Log("an information window has no text: the layer %s or the font is missing", Layer);
        return;
    }

    Node->SetText(Text, *m_Files.m_pFont, *m_Files.m_pFontTextures);
}

/** @brief A title takes the place of a line. Inferred from where the compositions have it: with one, the text begins a line lower. */
static int32_t GetWindowLines(const InfoWindowText& Text) noexcept
{
    return Text.m_LineCount + (Text.m_Title.empty() ? 0 : 1);
}

void WindowInfoWidget::OpenWindow(const InfoWindowText& Text)
{
    HideWindow();

    const std::string Name = "info_" + std::to_string(std::clamp(GetWindowLines(Text), kFewestLines, kMostLines)) + "line";
    m_Root = CompositionNode::Create(*m_Files.m_pWindow, "info.tanda", Name.c_str());

    if (!m_Root)
    {
        return;
    }

    for (const char* Layer : kHiddenLayers)
    {
        SetLayerVisible(*m_Root, Layer, false);
    }

    AddChoices(Text);
    m_Root->PlayMarker("open");
}

/** @brief 0x14045E650 (read): the smallest window has a second place for its choices, in its middle, for a text without a title. */
void WindowInfoWidget::AddChoices(const InfoWindowText& Text)
{
    const bool IsCentered = GetWindowLines(Text) <= kFewestLines && Text.m_Title.empty();
    const char* ListLayer = IsCentered ? "select_yesno_list_center" : "select_yesno_list";
    CompositionNode* Place = m_Root->FindComposition(ListLayer);
    std::unique_ptr<CompositionNode> List = CompositionNode::Create(*m_Files.m_pSelect, "select.tanda", "select_yesno_list");

    if (Place == nullptr || !List)
    {
        capgras::Log("an information window has no place for its choices");
        return;
    }

    if (Text.m_Choices.size() > std::size(kButtonLayers))
    {
        capgras::NotBuilt(0x14045E650, "an information window with more than two choices");
    }

    for (size_t Index = 0; Index < std::size(kButtonLayers); ++Index)
    {
        CompositionNode* Node = List->FindComposition(kButtonLayers[Index]);

        if (Node == nullptr || Index >= Text.m_Choices.size())
        {
            SetLayerVisible(*List, kButtonLayers[Index], false);
            continue;
        }

        SetText(*Node, "btn_txt", Text.m_Choices[Index]);

        CompositionNode* MarkPlace = Node->FindComposition("mark");
        std::unique_ptr<CompositionNode> Mark = CompositionNode::Create(*m_Files.m_pMark, "mark.tanda", "mark");
        Button Added = { Node, Mark.get() };

        if (MarkPlace != nullptr && Mark)
        {
            Mark->PlayMarker("hide");
            MarkPlace->Attach(std::move(Mark));
        }
        else
        {
            Added.m_pMark = nullptr;
        }

        m_Buttons.push_back(Added);
    }

    Place->SetVisible(true);
    m_pChoices = Place;
    Place->Attach(std::move(List));
}

/** @brief 0x140460460 (read). The windows of the digital world have a layer of their own for the text, which stays empty here. */
void WindowInfoWidget::ShowText(const InfoWindowText& Text)
{
    const bool HasTitle = !Text.m_Title.empty();
    CompositionNode* const Texts = m_Root ? m_Root->FindComposition(HasTitle ? "info_txt_b" : "info_txt_a") : nullptr;

    if (Texts == nullptr)
    {
        return;
    }

    if (HasTitle)
    {
        SetLayerVisible(*m_Root, "info_txt_a", false);
        SetLayerVisible(*m_Root, "info_txt_b", true);
        SetText(*Texts, "title_txt", Text.m_Title);
    }

    SetText(*Texts, HasTitle ? "info_txt" : "a_info_txt", Text.m_Text);
}

/** @brief 0x14045C560 and 0x14045C580 (read): the mark comes with its animation and goes at once. */
void WindowInfoWidget::SetMarked(int32_t Choice, bool IsMarked)
{
    if (Choice < 0 || static_cast<size_t>(Choice) >= m_Buttons.size() || m_Buttons[static_cast<size_t>(Choice)].m_pMark == nullptr)
    {
        return;
    }

    m_Buttons[static_cast<size_t>(Choice)].m_pMark->PlayMarker(IsMarked ? "open" : "hide");
}

void WindowInfoWidget::HideChoices(void)
{
    if (m_pChoices != nullptr)
    {
        m_pChoices->SetVisible(false);
    }
}

/** @brief 0x14045DA40 (read). */
void WindowInfoWidget::ShowWaitIcon(void)
{
    if (CompositionNode* Icon = m_Root ? m_Root->FindComposition("wait_icon") : nullptr)
    {
        Icon->SetVisible(true);
        Icon->PlayMarker("open");
    }
}

void WindowInfoWidget::CloseWindow(void)
{
    if (m_Root)
    {
        m_Root->PlayMarker("close");
    }
}

void WindowInfoWidget::HideWindow(void)
{
    m_Buttons.clear();
    m_pChoices = nullptr;
    m_Root.reset();
}

/** @brief The whole area of a choice's composition, as the game's widget file says: it names no layer for this. */
int32_t WindowInfoWidget::FindChoiceAt(float X, float Y) const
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
