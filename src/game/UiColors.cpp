#include "game/UiColors.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>

#include "capgras/Log.h"
#include "libtp/fnd/Hash.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/xon/Bxon.h"
#include "libtp/xon/ResXon.h"

/** @brief The file. Type name and id are retail's. */
struct UIFont
{
    static constexpr uint32_t kTypeId = 0x60C96434;

    struct Color
    {
        tp::xon::hash_utf8_ptr m_Name;
        float m_Text[4];
        float m_Shadow[4]; // 0x14048B110 (read)
    };

    uint32_t m_Count;
    tp::fnd::RelPtr<Color> m_Colors;
};

static_assert(sizeof(UIFont::Color) == 40 && sizeof(UIFont) == 8);

std::optional<ui_colors::TextColor> ui_colors::Find(const tp::res::ResourcePack& Pack, const char* Name)
{
    static constexpr const char* kFileName = "font_color_set.bxon";
    static constexpr float kGamma = 2.2f;

    const auto* const pFile = dynamic_cast<const tp::xon::ResXon*>(Pack.Find(tp::fnd::HashTextPtr(kFileName)));
    const UIFont* const pSet = pFile != nullptr ? pFile->GetPayload<UIFont>() : nullptr;
    std::span<const UIFont::Color> Colors;

    if (pSet != nullptr)
    {
        Colors = { pSet->m_Colors.Get(), pSet->m_Count };
    }

    const auto Found = std::ranges::find(Colors, tp::fnd::HashText(Name), [](const UIFont::Color& Color) { return Color.m_Name.m_Hash; });

    if (Found == Colors.end())
    {
        capgras::Log("the menus have no colour %s", Name);
        return std::nullopt;
    }

    const auto MakeLinear = [](const float (&Source)[4])
    {
        std::array<float, 3> Linear = {};
        std::transform(Source, Source + Linear.size(), Linear.begin(), [](float Value) { return std::pow(Value, kGamma); });

        return Linear;
    };

    return TextColor{ MakeLinear(Found->m_Text), MakeLinear(Found->m_Shadow) };
}

void ui_colors::Set(const tp::tanda::CompositionNode& Owner, const char* Layer, const std::optional<TextColor>& Color)
{
    if (auto* const pText = dynamic_cast<tp::tanda::TextNode*>(Owner.Find(Layer)))
    {
        pText->SetColor(Color ? std::optional(Color->m_Letters) : std::nullopt, Color ? std::optional(Color->m_Shadow) : std::nullopt);
    }
}
