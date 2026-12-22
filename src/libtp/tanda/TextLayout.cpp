#include "libtp/tanda/TextLayout.h"

#include <algorithm>

#include "capgras/Log.h"

namespace tp::tanda
{

// 0x14005BD90
static constexpr float kTrackingUnit = 0.0005f; // of a letter's own advance
static constexpr float kDefaultLineHeight = 1.2f;

static constexpr uint32_t kReplacementCharacter = 0xFFFD;
static constexpr uint32_t kLastFormatCode = 9;
static constexpr uint32_t kLineFeed = 10;
static constexpr uint32_t kCarriageReturn = 13;
static constexpr uint32_t kNoBreakSpace = 0xA0;

/** @brief A line's letters by their place in the list, and where the pen ended. */
struct Line
{
    size_t m_First = 0;
    size_t m_End = 0;
    float m_Width = 0.0f;
};

uint32_t TakeCharacter(std::string_view& Text) noexcept
{
    static constexpr uint8_t kTailMask = 0x3F;
    static constexpr uint32_t kTailBits = 6;

    if (Text.empty())
    {
        return 0;
    }

    const uint8_t First = static_cast<uint8_t>(Text.front());
    Text.remove_prefix(1);

    if (First < 0x80)
    {
        return First;
    }

    // How many bytes follow, from the number of leading ones.
    const size_t TailCount = First >= 0xF8 ? 0 : First >= 0xF0 ? 3 : First >= 0xE0 ? 2 : First >= 0xC0 ? 1 : 0;

    if (TailCount == 0 || Text.size() < TailCount)
    {
        return kReplacementCharacter;
    }

    uint32_t Code = First & (kTailMask >> TailCount);

    for (size_t Index = 0; Index < TailCount; ++Index)
    {
        const uint8_t Tail = static_cast<uint8_t>(Text[Index]);

        if ((Tail & ~kTailMask) != 0x80)
        {
            return kReplacementCharacter;
        }

        Code = (Code << kTailBits) | (Tail & kTailMask);
    }

    Text.remove_prefix(TailCount);

    return Code;
}

/** @brief How far a line of this width moves to the right in a box, or around a point when there is no box. */
static float GetLineShift(TextAlignX Align, float BoxWidth, float LineWidth)
{
    switch (Align)
    {
    case TextAlignX::Left:
        return 0.0f;
    case TextAlignX::Right:
        return BoxWidth - LineWidth;
    case TextAlignX::Center:
        return (BoxWidth - LineWidth) * 0.5f;
    default:
        capgras::NotBuilt(0x14005BD90, "justified text");
        return 0.0f;
    }
}

/** @brief The first line's baseline. Without a box it is the layer's own zero (0x14005B9E0, read). */
static float GetFirstBaseline(const TextSource& Style, const tpTandaFontSdfParam& Font, float Scale, float TextHeight)
{
    if (!Style.m_bHasBox)
    {
        return 0.0f;
    }

    switch (Style.m_AlignY)
    {
    case TextAlignY::Middle:
        return (Style.m_BoxHeight - TextHeight) * 0.5f + Scale * Font.m_Ascent;
    case TextAlignY::Bottom:
        return Style.m_BoxHeight - TextHeight + Scale * Font.m_Ascent;
    default:
        return Scale * Font.m_CapHeight;
    }
}

std::vector<Letter> LayOutText(std::string_view Text, const TextSource& Style, const ResFontSdf& Font)
{
    std::vector<Letter> Letters;

    if (Font.GetParam() == nullptr)
    {
        return Letters;
    }

    const tpTandaFontSdfParam& Param = *Font.GetParam();
    const float Scale = static_cast<float>(Style.m_Size) / static_cast<float>(Param.m_Size);
    const float Spacing = Scale * (1.0f + static_cast<float>(Style.m_Tracking) * kTrackingUnit);
    std::vector<Line> Lines(1);
    bool IsLineStart = true;

    // First along the lines: every line's first picture, not its pen, starts at 0.
    while (!Text.empty())
    {
        const uint32_t Code = TakeCharacter(Text);

        if (Code == kLineFeed)
        {
            Lines.push_back({ Letters.size(), Letters.size(), 0.0f });
            IsLineStart = true;
            continue;
        }

        if (Code <= kLastFormatCode)
        {
            capgras::NotBuilt(0x14005CEE0, "the codes for icons, sizes and colours inside a text");
            continue;
        }

        // The game's texts end their lines with both; retail puts them into one (0x14005CEE0).
        const FontGlyph* Glyph = Code != kCarriageReturn ? Font.FindGlyph(Code == kNoBreakSpace ? ' ' : Code) : nullptr;

        if (Glyph == nullptr)
        {
            continue;
        }

        Line& Current = Lines.back();
        Current.m_Width = IsLineStart ? -Glyph->m_OffsetX * Spacing : Current.m_Width;
        IsLineStart = false;

        const float Left = Current.m_Width + Scale * Style.m_ScaleX * Glyph->m_OffsetX;
        const float Top = Scale * Style.m_ScaleY * Glyph->m_OffsetY;
        Letters.push_back({ Glyph, Left, Top, Left + Scale * Style.m_ScaleX * static_cast<float>(Glyph->m_Width),
                            Top + Scale * Style.m_ScaleY * static_cast<float>(Glyph->m_Height) });
        Current.m_Width += Glyph->m_Advance * Spacing;
        Current.m_End = Letters.size();
    }

    // Then down, and to the sides.
    const float LineHeight = Style.m_LineHeight > 0 ? static_cast<float>(Style.m_LineHeight)
                                                    : static_cast<float>(Style.m_Size) * kDefaultLineHeight;
    const float BoxWidth = Style.m_bHasBox ? Style.m_BoxWidth : 0.0f;
    const float BoxX = Style.m_bHasBox ? Style.m_BoxX : 0.0f;
    const float BoxY = Style.m_bHasBox ? Style.m_BoxY : 0.0f;
    float Baseline = GetFirstBaseline(Style, Param, Scale, LineHeight * static_cast<float>(Lines.size()));

    for (const Line& Part : Lines)
    {
        if (Style.m_bHasBox && Part.m_Width > BoxWidth)
        {
            capgras::NotBuilt(0x14005BD90, "breaking a text's lines at the edge of its box");
        }

        const float ShiftX = BoxX + GetLineShift(Style.m_AlignX, BoxWidth, Part.m_Width);

        for (size_t Index = Part.m_First; Index < Part.m_End; ++Index)
        {
            Letters[Index].m_Left += ShiftX;
            Letters[Index].m_Right += ShiftX;
            Letters[Index].m_Top += BoxY + Baseline;
            Letters[Index].m_Bottom += BoxY + Baseline;
        }

        Baseline += LineHeight;
    }

    // A space has no picture.
    std::erase_if(Letters, [](const Letter& Value) { return Value.m_pGlyph->m_Width == 0 && Value.m_pGlyph->m_Height == 0; });

    return Letters;
}

} // namespace tp::tanda
