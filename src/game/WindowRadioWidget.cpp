#include "game/WindowRadioWidget.h"

#include "capgras/Log.h"

using tp::tanda::CompositionNode;
using tp::tanda::TextNode;

static constexpr const char* kFileName = "radio.tanda";
static constexpr const char* kCompositionName = "radio";

// The widget's own names for them are "message" and "talker_name" (0x1404A97B0, read); which layers these are is inferred.
static constexpr const char* kMessageLayer = "message_txt";
static constexpr const char* kTalkerLayer = "name_txt";

void WindowRadioWidget::SetFiles(const tp::res::ResourcePack& Pack, const UiFont& Font) noexcept
{
    m_Font = Font;
    m_Root = CompositionNode::Create(Pack, kFileName, kCompositionName);

    if (m_Root)
    {
        m_Root->PlayMarker("hide");
    }
}

void WindowRadioWidget::Update(float DeltaSeconds)
{
    if (m_Root)
    {
        m_Root->UpdateTree(DeltaSeconds);
    }
}

void WindowRadioWidget::Open(void)
{
    if (m_Root)
    {
        m_Root->PlayMarker("open", true);
    }
}

void WindowRadioWidget::Close(bool IsAtOnce)
{
    if (IsOpen())
    {
        m_Root->PlayMarker(IsAtOnce ? "hide" : "close");
    }
}

bool WindowRadioWidget::IsOpen(void) const noexcept
{
    return m_Root && !m_Root->IsAtMarker("hide");
}

bool WindowRadioWidget::IsReady(void) const noexcept
{
    return m_Root && m_Root->IsAtMarker("show");
}

void WindowRadioWidget::SetTexts(const std::string& Talker, const std::string& Message)
{
    if (m_Root && (!m_Font.SetText(*m_Root, kMessageLayer, Message) || !m_Font.SetText(*m_Root, kTalkerLayer, Talker)))
    {
        capgras::Log("the radio has no place for its text, or no font");
    }
}

void WindowRadioWidget::SetMessageOpacity(float Opacity) const noexcept
{
    if (tp::tanda::NodeBase* const pMessage = m_Root ? m_Root->Find(kMessageLayer) : nullptr)
    {
        pMessage->SetFade(Opacity);
    }
}

std::vector<std::string> WindowRadioWidget::BreakText(const std::string& Text) const
{
    const auto* const pMessage = m_Root ? dynamic_cast<const TextNode*>(m_Root->Find(kMessageLayer)) : nullptr;

    if (pMessage == nullptr || m_Font.m_pFont == nullptr)
    {
        return { Text };
    }

    std::vector<std::string> Lines;

    for (const std::string_view Line : pMessage->BreakText(Text, *m_Font.m_pFont, m_Font.GetLineBreak()))
    {
        Lines.emplace_back(Line);
    }

    return Lines;
}
