#include "libtp/tanda/ResFontSdf.h"

#include "capgras/Log.h"

namespace tp::tanda
{

static constexpr uint32_t kCodeLimit = 0x110000; // the end of Unicode

/** @brief Whether everything the document points at lies inside Bytes. Ours. */
static bool IsIntact(const tpTandaFontSdfParam& Param, const capgras::ByteRange& Bytes) noexcept
{
    if (!Param.m_Glyphs.IsInside(Bytes) || !Param.m_Textures.IsInside(Bytes) || Param.m_Size == 0)
    {
        return false;
    }

    for (const FontGlyph& Glyph : Param.m_Glyphs.Get())
    {
        if (Glyph.m_Code >= kCodeLimit || Glyph.m_TextureIndex >= Param.m_Textures.m_Count)
        {
            return false;
        }
    }

    for (const FontTexture& Texture : Param.m_Textures.Get())
    {
        if (!Bytes.ContainsText(Texture.m_Name.m_Text.Get()))
        {
            return false;
        }
    }

    return true;
}

void ResFontSdf::Init(void)
{
    const capgras::ByteRange Bytes(GetHeader().data(), GetHeader().size());

    if (xon::IsBxon(Bytes, GetHeader().data(), sizeof(tpTandaFontSdfParam)))
    {
        m_pParam = reinterpret_cast<const xon::BxonHeader*>(GetHeader().data())->GetPayload<tpTandaFontSdfParam>();
    }

    if (m_pParam == nullptr || !IsIntact(*m_pParam, Bytes))
    {
        capgras::Log("%s: damaged", GetName());
        m_pParam = nullptr;
        return;
    }

    // Retail takes the last glyph's code for the highest; ours looks at all of them.
    for (const FontGlyph& Glyph : m_pParam->m_Glyphs.Get())
    {
        if (Glyph.m_Code >= m_ByCode.size())
        {
            m_ByCode.resize(size_t{ Glyph.m_Code } + 1);
        }

        m_ByCode[Glyph.m_Code] = &Glyph;
    }
}

void ResFontSdf::Release(void)
{
    m_ByCode.clear();
    m_pParam = nullptr;
}

const ResFontSdf* FindFont(const res::ResourcePack& Pack)
{
    for (const auto& Entry : Pack.GetDepends())
    {
        if (!Entry.m_Pack)
        {
            continue;
        }

        for (const auto& File : Entry.m_Pack->GetResources())
        {
            if (const auto* Font = dynamic_cast<const ResFontSdf*>(File.get()))
            {
                return Font;
            }
        }
    }

    return nullptr;
}

} // namespace tp::tanda
