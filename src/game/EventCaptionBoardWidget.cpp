#include "game/EventCaptionBoardWidget.h"

#include <utility>

#include "capgras/Log.h"

using tp::tanda::CompositionNode;
using tp::tanda::NodeBase;

static constexpr const char* kFileName = "event_tile.tanda";
static constexpr const char* kCompositionName = "event";

// The layers behind the widget's own names, out of its parameter file.
static constexpr const char* kUpperBelt = "bg_01";
static constexpr const char* kUnderBelt = "bg_02";
static constexpr const char* kUpperBlackBelt = "bg_bl_01"; // UPPER_BLACK_BELT_TWO
static constexpr const char* kUnderBlackBelt = "bg_bl_02";
static constexpr const char* kTextLayer = "talk_txt";      // SUB_TITLES
static constexpr const char* kSkipNote = "skip";
static constexpr const char* kSkipText = "skip_txt";       // SKIP
static constexpr const char* kDarkSkipText = "skip_bl_txt"; // SKIP_BLACK

void EventCaptionBoardWidget::SetFiles(const tp::res::ResourcePack& Pack, const UiFont& Font)
{
    m_Font = Font;
    m_Root = CompositionNode::Create(Pack, kFileName, kCompositionName);

    if (!m_Root)
    {
        return;
    }

    m_Root->PlayMarker("hide");
    SetBlack(false);
    SetText("");
    HideSkipNote();

    SetSkipTextBlack(false);
}

void EventCaptionBoardWidget::SetSkipTextBlack(bool IsBlack) noexcept
{
    const CompositionNode* const pNote = m_Root ? m_Root->FindComposition(kSkipNote) : nullptr;

    for (const auto& [pName, IsShown] : { std::pair(kSkipText, !IsBlack), std::pair(kDarkSkipText, IsBlack) })
    {
        if (NodeBase* const pText = pNote != nullptr ? pNote->Find(pName) : nullptr)
        {
            pText->SetVisible(IsShown);
        }
    }
}

void EventCaptionBoardWidget::Open(bool AtOnce)
{
    if (m_Root && !m_Root->IsAtMarker("show"))
    {
        m_Root->PlayMarker(AtOnce ? "show" : "open");
    }
}

void EventCaptionBoardWidget::Close(bool AtOnce)
{
    if (IsOpen())
    {
        m_Root->PlayMarker(AtOnce ? "hide" : "close");
    }
}

bool EventCaptionBoardWidget::IsOpen(void) const noexcept
{
    return m_Root && !m_Root->IsAtMarker("hide");
}

void EventCaptionBoardWidget::SetLayerShown(const char* Name, bool IsShown) noexcept
{
    if (NodeBase* const pLayer = m_Root ? m_Root->Find(Name) : nullptr)
    {
        pLayer->SetVisible(IsShown);
    }
}

void EventCaptionBoardWidget::SetBeltsShown(bool IsShown) noexcept
{
    SetLayerShown(kUpperBelt, IsShown);
    SetLayerShown(kUnderBelt, IsShown);
}

void EventCaptionBoardWidget::SetBlack(bool IsBlack) noexcept
{
    SetBeltsShown(!IsBlack);
    SetLayerShown(kUpperBlackBelt, IsBlack);
    SetLayerShown(kUnderBlackBelt, IsBlack);
}

void EventCaptionBoardWidget::SetText(const std::string& Text)
{
    if (m_Root && !m_Font.SetText(*m_Root, kTextLayer, Text))
    {
        capgras::Log("the board below the picture has no place for its text, or no font");
    }
}

void EventCaptionBoardWidget::SetSkipText(const std::string& Text)
{
    const CompositionNode* const pNote = m_Root ? m_Root->FindComposition(kSkipNote) : nullptr;

    if (pNote != nullptr && !(m_Font.SetText(*pNote, kSkipText, Text) && m_Font.SetText(*pNote, kDarkSkipText, Text)))
    {
        capgras::Log("the note about skipping has no place for its text, or no font");
    }
}

void EventCaptionBoardWidget::PlaySkipNote(const char* Marker)
{
    if (CompositionNode* const pNote = m_Root ? m_Root->FindComposition(kSkipNote) : nullptr)
    {
        pNote->PlayMarker(Marker, true);
    }
}

void EventCaptionBoardWidget::Update(float DeltaSeconds)
{
    if (m_Root)
    {
        m_Root->UpdateTree(DeltaSeconds);
    }
}
