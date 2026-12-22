#include "game/WeaponPicture.h"

#include <algorithm>
#include <string>

#include "libtp/fnd/Hash.h"

using tp::tanda::SpriteNode;
using tp::tanda::TextPictures;

bool WeaponPicture::Create(const tp::tanda::CompositionNode& Owner, const char* Layer, const tp::res::ResourcePack& Pack)
{
    m_pNode = menu_parts::Attach(Owner, Layer, Pack, kPart);

    if (m_pNode != nullptr)
    {
        m_pNode->PlayMarker("show");
    }

    return m_pNode != nullptr;
}

/** @brief By the model's name, whose last digit is the level. 0x1403C09B0 (read). */
static TextPictures::Picture FindPicture(std::string Name, int32_t Level)
{
    static constexpr char kDocument[] = "arms_img.";
    static constexpr int32_t kHighestDigit = 9;

    if (Name.empty())
    {
        return {};
    }

    Name.back() = static_cast<char>('0' + std::clamp(Level, 0, kHighestDigit));

    return tp::tanda::FindCommonPicture(tp::fnd::HashText((kDocument + Name).c_str()));
}

bool WeaponPicture::Show(const snow::WeaponSpec& Weapon, int32_t Level)
{
    // Which layer is for which kind is inferred from their names.
    static constexpr const char* kLayers[] = { "sword_img", "lsword_img", "spear_img" };

    if (m_pNode == nullptr)
    {
        return false;
    }

    const char* const pModel = Weapon.m_Model.Get();
    const std::string Name = pModel != nullptr ? pModel : "";
    TextPictures::Picture Found = FindPicture(Name, Level);

    if (Found.m_pSprite == nullptr)
    {
        Found = FindPicture(Name, 0); // retail takes the name as it stands in the table, which ends with a 0
    }

    const bool HasPicture = Found.m_pSprite != nullptr && Found.m_pTexture != nullptr;

    for (size_t Kind = 0; Kind < std::size(kLayers); ++Kind)
    {
        auto* const pLayer = dynamic_cast<SpriteNode*>(m_pNode->Find(kLayers[Kind]));

        if (pLayer == nullptr)
        {
            continue;
        }

        const bool IsShown = HasPicture && Kind == static_cast<size_t>(Weapon.m_Kind);
        pLayer->SetVisible(IsShown);

        if (IsShown)
        {
            pLayer->SetPicture(Found);
        }
    }

    return HasPicture;
}
