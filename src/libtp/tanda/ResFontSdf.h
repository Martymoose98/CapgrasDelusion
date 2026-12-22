#pragma once

#include <span>
#include <vector>

#include "libtp/res/Resource.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/TandaParam.h"

namespace tp::tanda
{

/** @brief One character. The offsets go from the pen to the picture's left top corner, in the font's own size; down is positive. */
struct FontGlyph
{
    uint32_t m_Code; // Unicode; the glyphs are sorted by it
    float m_Left;    // texture coordinates
    float m_Top;
    float m_Right;
    float m_Bottom;
    float m_OffsetX;
    float m_OffsetY;
    float m_Advance;
    uint16_t m_Width; // of the picture, in pixels
    uint16_t m_Height;
    uint8_t m_TextureIndex;
    uint8_t m_Channel;    // which of red, green, blue and alpha holds the distance
    uint8_t m_UsesMedian; // 1: the distance is the middle one of red, green and blue
    uint8_t m_Padding;
};

static_assert(sizeof(FontGlyph) == 40);

struct FontTexture
{
    xon::hash_utf8_ptr m_Name; // without the ".rtex" of the file
    uint16_t m_Width;
    uint16_t m_Height;
};

static_assert(sizeof(FontTexture) == 12);

/**
 * @brief The payload of a .bfnt file: a font as distance fields. The type name and id are retail's (0x1408DEAB0, read), the names of the
 * fields ours, from what 0x14005BD90 and 0x1400669C0 do with them.
 */
struct tpTandaFontSdfParam
{
    static constexpr uint32_t kTypeId = 0x43028B56;

    fnd::RelPtr<char> m_Name;
    float m_Ascent;       // baseline of a line that is centred or at the bottom
    float m_Descent;      // negative
    float m_Unknown;      // twice the size
    float m_CapHeight;    // baseline of the first line of a text that is at the top
    float m_DistanceSize; // how many pixels the distances reach from one end to the other
    uint16_t m_Size;      // what all of these are measured in
    uint16_t m_Padding;
    Table<FontGlyph> m_Glyphs;
    Table<FontTexture> m_Textures;
};

static_assert(sizeof(tpTandaFontSdfParam) == 44);

/** @brief A .bfnt file of a loaded PACK. Class name from RTTI (vtable 0x140CE87C8). */
class ResFontSdf final : public res::Resource
{
public:
    /** @brief Checks the type and makes the table from code to glyph. 0x140838250 (read). */
    void Init(void) override;

    /** @brief 0x140838410 (read). */
    void Release(void) override;

    /** @brief Null for a damaged file. */
    const tpTandaFontSdfParam* GetParam(void) const noexcept { return m_pParam; }

    /** @brief Null when the font does not have the character. 0x1408385E0 (read). */
    const FontGlyph* FindGlyph(uint32_t Code) const noexcept { return Code < m_ByCode.size() ? m_ByCode[Code] : nullptr; }

private:
    const tpTandaFontSdfParam* m_pParam = nullptr;
    std::vector<const FontGlyph*> m_ByCode;
};

/** @brief The first font among the PACKs that Pack depends on; null when there is none. 0x1408392A0 (read). */
const ResFontSdf* FindFont(const res::ResourcePack& Pack);

} // namespace tp::tanda
