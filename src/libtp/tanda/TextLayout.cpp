#include "libtp/tanda/TextLayout.h"

#include <algorithm>
#include <cmath>
#include <string_view>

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

/** @brief The code before the number of a picture. */
static constexpr uint32_t kPictureCode = 1;

/** @brief The picture whose number comes next in the text; none if nobody knows it. */
static TextPictures::Picture TakePicture(std::string_view& Text)
{
    const uint32_t Number = Text.empty() ? 0 : TakeCharacter(Text);
    const TextPictures* const pPictures = GetTextPictures();

    return pPictures != nullptr ? pPictures->Find(Number) : TextPictures::Picture();
}

/** @brief A glyph as the text shows it; null for what has none. */
static const FontGlyph* FindShownGlyph(const ResFontSdf& Font, uint32_t Code) noexcept
{
    return Code > kLastFormatCode && Code != kCarriageReturn ? Font.FindGlyph(Code == kNoBreakSpace ? ' ' : Code) : nullptr;
}

/** @brief The letters' pens of a text's size and tracking: how far one goes for a unit of the font. 0x14005BD90 (read). */
static float GetSpacing(const TextSource& Style, const tpTandaFontSdfParam& Param) noexcept
{
    const float Scale = static_cast<float>(Style.m_Size) / static_cast<float>(Param.m_Size);

    return Scale * (1.0f + static_cast<float>(Style.m_Tracking) * kTrackingUnit);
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
    const float Spacing = GetSpacing(Style, Param);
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

        if (Code == kPictureCode)
        {
            const TextPictures::Picture Picture = TakePicture(Text);

            if (Picture.m_pSprite == nullptr)
            {
                continue;
            }

            // In its own size, whatever that of the letters is. At the beginning of a line its origin counts twice, as in retail.
            const Sprite& Source = *Picture.m_pSprite;
            Line& Current = Lines.back();
            Current.m_Width = IsLineStart ? -Source.m_OriginX : Current.m_Width;
            IsLineStart = false;

            const float Left = Current.m_Width - Source.m_OriginX;
            const float Top = -Source.m_OriginY;
            Letters.push_back({ nullptr, Left, Top, Left + static_cast<float>(Source.m_Width), Top + static_cast<float>(Source.m_Height),
                                Picture });
            Current.m_Width += Source.m_Advance;
            Current.m_End = Letters.size();
            continue;
        }

        if (Code <= kLastFormatCode)
        {
            capgras::NotBuilt(0x14005CEE0, "the codes for sizes, colours and fonts inside a text");
            continue;
        }

        // The game's texts end their lines with both; retail puts them into one (0x14005CEE0).
        const FontGlyph* Glyph = FindShownGlyph(Font, Code);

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
                            Top + Scale * Style.m_ScaleY * static_cast<float>(Glyph->m_Height), {} });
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

    for (const Line& Row : Lines)
    {
        const bool HasSeveral = Row.m_End - Row.m_First > 1; // a single letter stays, whatever its box

        if (Style.m_bHasBox && HasSeveral && Row.m_Width > BoxWidth)
        {
            capgras::NotBuilt(0x14005BD90, "breaking a text's lines at the edge of its box");
        }

        const float ShiftX = BoxX + GetLineShift(Style.m_AlignX, BoxWidth, Row.m_Width);

        for (size_t Index = Row.m_First; Index < Row.m_End; ++Index)
        {
            Letter& Part = Letters[Index];
            Part.m_Left += ShiftX;
            Part.m_Right += ShiftX;
            Part.m_Top += BoxY + Baseline;
            Part.m_Bottom += BoxY + Baseline;

            // Pictures stand on whole pixels (0x140059690, read).
            if (Part.m_pGlyph == nullptr)
            {
                const float Left = std::floor(Part.m_Left);
                const float Top = std::floor(Part.m_Top);
                Part.m_Right += Left - Part.m_Left;
                Part.m_Bottom += Top - Part.m_Top;
                Part.m_Left = Left;
                Part.m_Top = Top;
            }
        }

        Baseline += LineHeight;
    }

    // A space has no picture.
    std::erase_if(Letters, [](const Letter& Value)
                  { return Value.m_pGlyph != nullptr && Value.m_pGlyph->m_Width == 0 && Value.m_pGlyph->m_Height == 0; });

    return Letters;
}

// ---- Breaking lines --------------------------------------------------------------------------------------------------------------

/** @brief Signs that do not begin a line, and those that do not end one: the texts at 0x1412F3B58 and 0x1412F3B60. */
static constexpr std::u32string_view kNotAtStart = U"、，。．・：；？！－…ゝゞ々）」]』】ぁぃぅぇぉっゃゅょゎんァィゥェォッャュョヮン";
static constexpr std::u32string_view kNotAtEnd = U"（「[『【";

/** @brief How many bytes of a line fit into the box; all of them if it is short enough. */
static size_t GetFittingSize(std::string_view Line, const TextSource& Style, const ResFontSdf& Font)
{
    const float Spacing = GetSpacing(Style, *Font.GetParam());
    float Pen = 0.0f;
    bool IsFirst = true;

    for (std::string_view Rest = Line; !Rest.empty();)
    {
        const size_t Position = Line.size() - Rest.size();
        const uint32_t Code = TakeCharacter(Rest);
        const Sprite* const pPicture = Code == kPictureCode ? TakePicture(Rest).m_pSprite : nullptr;
        const FontGlyph* const pGlyph = Code != kPictureCode ? FindShownGlyph(Font, Code) : nullptr;

        if (pGlyph == nullptr && pPicture == nullptr)
        {
            continue;
        }

        const float Start = pPicture != nullptr ? -pPicture->m_OriginX : -pGlyph->m_OffsetX * Spacing;
        Pen = (IsFirst ? Start : Pen) + (pPicture != nullptr ? pPicture->m_Advance : pGlyph->m_Advance * Spacing);
        IsFirst = false;

        if (Pen > Style.m_BoxWidth)
        {
            return Position;
        }
    }

    return Line.size();
}

/** @brief Whether a byte of UTF-8 belongs to a character that has begun before it. */
static bool IsTail(char Byte) noexcept
{
    static constexpr uint8_t kKindMask = 0xC0;
    static constexpr uint8_t kTail = 0x80;

    return (static_cast<uint8_t>(Byte) & kKindMask) == kTail;
}

/** @brief Moves the end of a line by one sign if the two signs there may not be parted. */
static size_t MoveLineEnd(std::string_view Line, size_t End) noexcept
{
    std::string_view Rest = Line.substr(End);
    const uint32_t Next = TakeCharacter(Rest);

    if (kNotAtStart.find(static_cast<char32_t>(Next)) != std::u32string_view::npos)
    {
        return Line.size() - Rest.size();
    }

    size_t Last = End - 1;

    while (Last > 0 && IsTail(Line[Last]))
    {
        --Last;
    }

    std::string_view Before = Line.substr(Last);

    return Last > 0 && kNotAtEnd.find(static_cast<char32_t>(TakeCharacter(Before))) != std::u32string_view::npos ? Last : End;
}

std::vector<std::string_view> BreakText(std::string_view Text, const TextSource& Style, const ResFontSdf& Font, LineBreak Kind)
{
    std::vector<std::string_view> Lines;

    while (!Text.empty())
    {
        const size_t LineEnd = Text.find('\n');
        std::string_view Line = Text.substr(0, LineEnd);
        Text.remove_prefix(LineEnd != std::string_view::npos ? LineEnd + 1 : Text.size());

        while (true)
        {
            size_t End = Style.m_bHasBox && Font.GetParam() != nullptr ? GetFittingSize(Line, Style, Font) : Line.size();

            if (End == 0 || End == Line.size())
            {
                break;
            }

            size_t Next = End;

            if (Kind == LineBreak::Characters)
            {
                End = MoveLineEnd(Line, End);
                Next = End;
            }
            else if (const size_t Space = Line.rfind(' ', End); Space != std::string_view::npos && Space > 0)
            {
                End = Space;
                Next = Space + 1;
            }

            Lines.push_back(Line.substr(0, End));
            Line.remove_prefix(Next);
        }

        Lines.push_back(Line);
    }

    return Lines;
}

} // namespace tp::tanda
