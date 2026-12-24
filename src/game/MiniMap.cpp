#include "game/MiniMap.h"

#include <algorithm>

#include "capgras/Log.h"
#include "game/CScriptMan.h"
#include "game/CTalkWindow.h"
#include "game/UIManager.h"
#include "libtp/fwk/ResourceManager.h"

using tp::tanda::CompositionNode;
using tp::tanda::Vector2;

MiniMap& MiniMap::GetInstance(void)
{
    static MiniMap s_Instance;

    return s_Instance;
}

void MiniMap::SetFiles(const tp::res::ResourcePack& Battle, const tp::res::ResourcePack& Icons, const UiFont& Font) noexcept
{
    m_pBattle = &Battle;
    m_pIcons = &Icons;
    m_pFont = &Font;
}

void MiniMap::Finalize(void) noexcept
{
    Clear();
    m_pBattle = nullptr;
    m_pIcons = nullptr;
    m_pFont = nullptr;
}

void MiniMap::Clear(void) noexcept
{
    m_Root.reset();
    m_Pack = {};
    m_Picture.Clear();
    m_pFrame = nullptr;
    m_pGoal = nullptr;
    m_Number = AreaMap::kNone;
    m_bIsOn = true;
    m_bShows = false;
    m_bHasFailed = false;
}

void MiniMap::SetMap(int32_t Number)
{
    const AreaMap* const pMap = AreaMap::Get(Number);

    if (Number == m_Number || pMap == nullptr)
    {
        return;
    }

    const AreaMap* const pOld = AreaMap::Get(m_Number);
    m_Number = Number;

    // The floors of a house change without a new file.
    if (pOld == nullptr || pOld->m_PictureHash != pMap->m_PictureHash)
    {
        const bool IsOn = m_bIsOn;
        Clear();
        m_Number = Number;
        m_bIsOn = IsOn;
        m_Pack = tp::fwk::ResourceManager::GetInstance().LoadByHash(pMap->m_PictureHash);
    }
}

void MiniMap::SetOn(bool IsOn, bool AtOnce) noexcept
{
    m_bIsOn = IsOn;

    if (m_Root && AtOnce && m_bShows != IsOn && (!IsOn || MayShow()))
    {
        m_bShows = IsOn;
        m_Root->PlayMarker(IsOn ? "show" : "hide");
    }
}

const CompositionNode* MiniMap::GetRoot(void) const noexcept
{
    return m_Root && !m_Root->IsAtMarker("hide") ? m_Root.get() : nullptr;
}

// ---- The picture -----------------------------------------------------------------------------------------------------------------

void MiniMap::CreatePicture(const AreaMap& Map)
{
    m_Root = CompositionNode::Create(*m_pBattle, "battle.tanda", "mini_map");
    const CompositionNode* const pAround = m_Root ? m_Root->FindComposition("map_frame") : nullptr;
    m_pFrame = pAround != nullptr ? pAround->FindComposition("map_space") : nullptr;
    CompositionNode* const pPlace = m_pFrame != nullptr ? m_pFrame->FindComposition("map_img") : nullptr;

    if (pPlace == nullptr || !m_Picture.Create(Map, m_Number, AreaPicture::Use::Small, *pPlace, *m_Pack, *m_pIcons, *m_pFont))
    {
        capgras::Log("the small map number %d cannot be shown", m_Number);
        m_Root.reset();
        m_bHasFailed = true;

        return;
    }

    // An empty place in the frame, and the sign out of the file that has them all.
    static constexpr const char* kGoalSign = "target_icon";

    m_pGoal = m_Root->FindComposition(kGoalSign);
    m_pGoal = m_pGoal == nullptr && pAround != nullptr ? pAround->FindComposition(kGoalSign) : m_pGoal;

    std::unique_ptr<CompositionNode> Sign = m_pGoal != nullptr ? CompositionNode::Create(*m_pIcons, "map_icon.tanda", kGoalSign) : nullptr;

    if (Sign)
    {
        Sign->PlayMarker("show");
        m_pGoal->Attach(std::move(Sign));
    }
    else
    {
        capgras::Log("the small map has no sign for where to go");
    }

    m_Root->PlayMarker("hide");
}

void MiniMap::UpdateGoal(const AreaMap& Map, const Vector2& Frame)
{
    if (m_pGoal == nullptr)
    {
        return;
    }

    const std::optional<Vector2> Way = m_Picture.GetWayToGoal(Map);
    m_pGoal->SetVisible(Way.has_value());

    if (Way)
    {
        const Vector2 Half = { Frame.m_X / 2, Frame.m_Y / 2 };
        m_pGoal->SetOffset({ std::clamp(Way->m_X, -Half.m_X, Half.m_X), std::clamp(Way->m_Y, -Half.m_Y, Half.m_Y) });
    }
}

// ---- A frame ---------------------------------------------------------------------------------------------------------------------

/** @brief Not while anything is paused, somebody speaks or a menu is open. In 0x14045ACE2 (read). */
bool MiniMap::MayShow(void)
{
    return CScriptMan::GetInstance().GetPause() == 0 && !CTalkWindow::GetInstance().IsOpen() && !UIManager::GetInstance().IsAnyOpen();
}

void MiniMap::Update(float DeltaSeconds)
{
    const AreaMap* const pMap = AreaMap::Get(m_Number);

    if (pMap == nullptr || m_pBattle == nullptr || m_bHasFailed || !m_Pack || m_Pack->IsLoading())
    {
        return;
    }

    if (!m_Root)
    {
        CreatePicture(*pMap);
    }

    if (!m_Root)
    {
        return;
    }

    const bool Shows = m_bIsOn && MayShow();

    if (Shows != m_bShows)
    {
        m_bShows = Shows;
        m_Root->PlayMarker(Shows ? "open" : "close");
    }

    const Vector2 Frame = m_pFrame->GetSize();
    m_Picture.Update(*pMap, m_Number, &Frame);
    UpdateGoal(*pMap, Frame);
    m_Root->UpdateTree(DeltaSeconds);
}
