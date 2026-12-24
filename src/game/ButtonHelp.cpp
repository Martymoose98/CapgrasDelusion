#include "game/ButtonHelp.h"

#include <algorithm>
#include <string>

#include "game/ButtonSigns.h"

using tp::tanda::CompositionNode;

bool ButtonHelp::Create(const tp::res::ResourcePack& Pack, const UiFont& Font, const CTextDataMan& Texts)
{
    Clear();
    m_Root = CompositionNode::Create(Pack, "explanation.tanda", "explanation");
    m_pFont = &Font;
    m_pTexts = &Texts;

    if (m_Root)
    {
        m_Root->PlayMarker("hide");
    }

    return m_Root != nullptr;
}

void ButtonHelp::Clear(void) noexcept
{
    m_Root.reset();
    m_pFont = nullptr;
    m_pTexts = nullptr;
    m_Entries.clear();
    m_bIsShown = false;
}

/** @brief The time of the plate behind the words says how far it reaches, and that goes by their length: 0x140448D30, 0x140449050 (read). */
void ButtonHelp::Write(void)
{
    static constexpr const char* kBehindWords = "  "; // retail has one blank, in a text of its own width
    static constexpr float kPlateBehindWords = 0.08f; // a share of the plate

    CompositionNode* const pGroup = m_Root->FindComposition("explanation_group");
    CompositionNode* const pLine = pGroup != nullptr ? pGroup->FindComposition("explanation_txt") : nullptr;
    const ButtonSigns& Signs = ButtonSigns::GetInstance();
    m_Revision = Signs.GetRevision();

    if (pLine == nullptr)
    {
        return;
    }

    std::string Text;

    for (const Entry& One : m_Entries)
    {
        ButtonSigns::Append(Text, Signs.GetSignOfPlace(static_cast<uint32_t>(One.m_Button)));
        Text += m_pTexts->Get(static_cast<int32_t>(One.m_Words)) + kBehindWords;
    }

    m_pFont->SetText(*pLine, "explanation_txt", Text);
    pLine->PlayMarker("show");

    const auto* const pText = dynamic_cast<const tp::tanda::TextNode*>(pLine->Find("explanation_txt"));
    const tp::tanda::NodeBase* const pPlate = pGroup->Find("explanation_plate");

    if (pText != nullptr && pPlate != nullptr && !pText->GetLetters().empty() && pPlate->GetLayer()->m_Width != 0)
    {
        const float Length = pText->GetLetters().back().m_Left - pText->GetLetters().front().m_Left;
        pGroup->SetTimeShare(Length / static_cast<float>(pPlate->GetLayer()->m_Width) + kPlateBehindWords);
    }
}

void ButtonHelp::Show(std::span<const Entry> Entries)
{
    if (!m_Root || (m_bIsShown && std::ranges::equal(Entries, m_Entries)))
    {
        return;
    }

    m_Entries.assign(Entries.begin(), Entries.end());
    Write();

    if (!m_bIsShown)
    {
        m_bIsShown = true;
        m_Root->PlayMarker("open");
    }
}

void ButtonHelp::Hide(void)
{
    if (m_Root && m_bIsShown)
    {
        m_bIsShown = false;
        m_Root->PlayMarker("close");
    }
}

void ButtonHelp::Update(float DeltaSeconds)
{
    if (!m_Root)
    {
        return;
    }

    if (m_bIsShown && m_Revision != ButtonSigns::GetInstance().GetRevision())
    {
        Write();
    }

    m_Root->UpdateTree(DeltaSeconds);
}

const CompositionNode* ButtonHelp::GetRoot(void) const noexcept
{
    return m_Root && !m_Root->IsAtMarker("hide") ? m_Root.get() : nullptr;
}
