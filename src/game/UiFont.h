#pragma once

#include <string>

#include "game/TextLanguage.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"
#include "libtp/tanda/ResFontSdf.h"

/** @brief What every window with a text needs: the letters of the player's language. The PACK must outlive whoever uses it. */
struct UiFont
{
    TextLanguage m_Language = TextLanguage::English;
    const tp::tanda::ResFontSdf* m_pFont = nullptr;
    const tp::res::ResourcePack* m_pTextures = nullptr;

    /** @brief How lines are broken: Japanese and Chinese have no spaces. 0x1404ECFB0 (read). */
    tp::tanda::LineBreak GetLineBreak(void) const noexcept
    {
        const bool HasNoSpaces = m_Language == TextLanguage::Japanese || m_Language == TextLanguage::SimplifiedChinese ||
                                 m_Language == TextLanguage::TraditionalChinese;

        return HasNoSpaces ? tp::tanda::LineBreak::Characters : tp::tanda::LineBreak::Words;
    }

    /** @brief Puts a text into the layer of that name; false when there is no such text layer. */
    bool SetText(const tp::tanda::CompositionNode& Owner, const char* Layer, const std::string& Text) const
    {
        auto* const pNode = dynamic_cast<tp::tanda::TextNode*>(Owner.Find(Layer));

        if (pNode == nullptr || m_pFont == nullptr)
        {
            return false;
        }

        pNode->SetText(Text, *m_pFont, *m_pTextures);

        return true;
    }

    /** @brief The same with the text that is in the file, for the few that the game leaves as they are: a slash, for one. */
    bool SetOwnText(const tp::tanda::CompositionNode& Owner, const char* Layer) const
    {
        const auto* const pNode = dynamic_cast<const tp::tanda::TextNode*>(Owner.Find(Layer));
        const tp::tanda::Layer* const pLayer = pNode != nullptr ? pNode->GetLayer() : nullptr;
        const char* const pText = pLayer != nullptr ? pLayer->GetSource<tp::tanda::TextSource>().m_Text.Get() : nullptr;

        return pText != nullptr && SetText(Owner, Layer, pText);
    }
};
