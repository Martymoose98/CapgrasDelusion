#include "game/FragmentPicture.h"

#include <cstdio>
#include <iterator>

static constexpr size_t kNameSize = 32;

/** @brief A piece in the file: the letter in the names of its layers and markers, and its own name. In the order of the pieces. */
struct FragmentNames
{
    const char* m_Letter;
    const char* m_TextLayer;
    int32_t m_Text;
};

static constexpr FragmentNames kFragments[] = {
    { "b", "key_txt_02", 6800300 }, { "d", "key_txt_04", 6800200 }, { "a", "key_txt_01", 6800100 },
    { "e", "key_txt_05", 6800000 }, { "c", "key_txt_03", 6800400 },
};

static_assert(std::size(kFragments) == FragmentPicture::kCount);

bool FragmentPicture::Create(const BookTools& Tools, tp::tanda::CompositionNode* pContent)
{
    m_pContent = pContent;

    if (m_pContent == nullptr)
    {
        return false;
    }

    for (const FragmentNames& One : kFragments)
    {
        Tools.SetHeading(*m_pContent, One.m_TextLayer, Tools.GetText(One.m_Text));
    }

    return true;
}

void FragmentPicture::SetShown(size_t Which, bool IsShown) const
{
    static constexpr const char* kLayers[] = { "skbn_%s", "skbn_%s_fade", "skbn_%s_sh" };

    for (const char* const pLayer : kLayers)
    {
        char Name[kNameSize];
        snprintf(Name, sizeof(Name), pLayer, kFragments[Which].m_Letter);
        BookTools::SetShown(*m_pContent, Name, IsShown);
    }
}

void FragmentPicture::PlayFirst(size_t Which) const
{
    char Marker[kNameSize];
    snprintf(Marker, sizeof(Marker), "firstopen_%s", kFragments[Which].m_Letter);
    m_pContent->PlayMarker(Marker, true);
}
