#include "game/ItemNotes.h"

#include <optional>

#include "capgras/Log.h"
#include "game/ActionMarkerRings.h"
#include "game/ActorPlayable.h"
#include "game/CItemDatabase.h"
#include "game/CScriptMan.h"
#include "game/LevelUpNotice.h"
#include "game/MenuParts.h"
#include "game/PlayableManager.h"
#include "game/TextDataMan.h"
#include "game/TextTags.h"
#include "libtp/fnd/Hash.h"

using tp::tanda::CompositionNode;
using tp::tanda::Vector2;

ItemNotes& ItemNotes::GetInstance(void)
{
    static ItemNotes s_Instance;

    return s_Instance;
}

void ItemNotes::SetFiles(const tp::res::ResourcePack& Pack, const tp::res::ResourcePack& Icon, const UiFont& Font) noexcept
{
    m_pPack = &Pack;
    m_pIcon = &Icon;
    m_pFont = &Font;
}

void ItemNotes::Finalize(void) noexcept
{
    Clear();
    m_pPack = nullptr;
    m_pIcon = nullptr;
    m_pFont = nullptr;
}

void ItemNotes::Clear(void) noexcept
{
    m_Notes = {};
    m_Waiting.clear();
    m_Next = 0;
}

void ItemNotes::Note::Close(void)
{
    if (m_Root && !m_bCloses)
    {
        m_bCloses = true;
        m_Root->PlayMarker(m_bFromAbove ? "top_close" : "close");
    }
}

/** @brief The picture in front of the name, by what kind of thing it is: 0x140464EE0 with 0x14044CB00 (read), the names out of UIIconParam. */
static const char* GetIconName(const ItemRecord& Item) noexcept
{
    switch (Item.m_Flags)
    {
    case ItemRecord::Flag_Usable:
        return "icon_set.item_01_drug";
    case ItemRecord::Flag_Material:
        return "icon_set.item_02_material";
    case ItemRecord::Flag_Fishing:
        return "icon_set.item_03_fish";
    case ItemRecord::Flag_Garden:
        return "icon_set.item_04_farm";
    case ItemRecord::Flag_Key:
    case ItemRecord::Flag_Map:
        return "icon_set.item_05_special";
    default:
        return nullptr;
    }
}

void ItemNotes::Begin(int32_t Item)
{
    const ItemRecord* const pRecord = CItemDatabase::GetInstance().Find(Item);
    std::unique_ptr<CompositionNode> Root = pRecord != nullptr ? CompositionNode::Create(*m_pPack, "item_get.tanda", "head") : nullptr;
    const CompositionNode* const pLine = Root ? Root->FindComposition("item") : nullptr;

    if (pLine == nullptr)
    {
        capgras::Log("there is no note for item %d", Item);

        return;
    }

    m_pFont->SetText(*pLine, "name_txt", ExpandTextTags(CTextDataMan::GetInstance().Get(pRecord->m_NameText)));

    const char* const pIcon = GetIconName(*pRecord);
    const CompositionNode* const pPart = menu_parts::Attach(*pLine, "menu_icon", *m_pIcon, menu_parts::kIcon);
    auto* const pPicture = pPart != nullptr ? dynamic_cast<tp::tanda::SpriteNode*>(pPart->Find("icon_img")) : nullptr;

    if (pPicture != nullptr)
    {
        pPicture->SetVisible(pIcon != nullptr);
        pPicture->SetPicture(pIcon != nullptr ? tp::tanda::FindCommonPicture(tp::fnd::HashText(pIcon)) : tp::tanda::TextPictures::Picture());
    }

    m_Notes[1 - m_Next].Close();
    m_Notes[m_Next] = { std::move(Root), 0.0f, LevelUpNotice::LooksFromAbove() };
    m_Notes[m_Next].m_Root->PlayMarker("open");
    m_Next = 1 - m_Next;
}

void ItemNotes::Show(int32_t Item)
{
    static constexpr size_t kMostWaiting = 63;

    if (m_pPack == nullptr)
    {
        return;
    }

    if (m_Waiting.empty() && !m_Notes[m_Next].m_Root)
    {
        Begin(Item);
    }
    else if (m_Waiting.size() < kMostWaiting)
    {
        m_Waiting.push_back(Item);
    }
}

void ItemNotes::UpdateNote(Note& Which, float DeltaSeconds) const
{
    static constexpr float kShownSeconds = 2.0f;  // 0x140D4F098
    static constexpr float kAboveWaist = 0.35f;   // 0x1412E22C8, of the first player; 0.45 and 0.5 of the others
    static constexpr Vector2 kMiddle = { 960.0f, 540.0f }; // of the canvas

    if (!Which.m_Root)
    {
        return;
    }

    if (const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
    {
        const tp::K_MATH::CVector Height = { 0.0f, Which.m_bFromAbove ? 0.0f : kAboveWaist, 0.0f };
        const std::optional<Vector2> Point = ActionMarkerRings::FindOnCanvas(pPlayer->GetWaist() + Height);
        Which.m_bIsInPicture = Point.has_value();

        if (Point)
        {
            Which.m_Root->SetOffset({ Point->m_X - kMiddle.m_X, Point->m_Y - kMiddle.m_Y });
        }
    }

    Which.m_Seconds += DeltaSeconds;

    if (Which.m_Seconds > kShownSeconds && Which.m_Root->IsAtMarker("show"))
    {
        Which.Close();
    }

    Which.m_Root->UpdateTree(DeltaSeconds);

    if (Which.m_Root->IsAtMarker("hide"))
    {
        Which = {};
    }
}

void ItemNotes::Update(float DeltaSeconds)
{
    if (CScriptMan::GetInstance().GetPause() != 0)
    {
        return;
    }

    for (Note& Next : m_Notes)
    {
        UpdateNote(Next, DeltaSeconds);
    }

    if (!m_Waiting.empty() && !m_Notes[m_Next].m_Root)
    {
        const int32_t Item = m_Waiting.front();
        m_Waiting.pop_front();
        Begin(Item);
    }
}

std::array<const CompositionNode*, 2> ItemNotes::GetRoots(void) const noexcept
{
    const auto GetRoot = [](const Note& Which) { return Which.m_bIsInPicture ? Which.m_Root.get() : nullptr; };

    return { GetRoot(m_Notes[0]), GetRoot(m_Notes[1]) };
}
