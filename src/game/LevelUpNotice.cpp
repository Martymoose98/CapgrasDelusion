#include "game/LevelUpNotice.h"

#include <optional>
#include <string>

#include "capgras/Log.h"
#include "game/ActionMarkerRings.h"
#include "game/ActorPlayable.h"
#include "game/CCamera.h"
#include "game/CScriptMan.h"
#include "game/PlayableManager.h"
#include "game/TextDataMan.h"
#include "game/TextTags.h"

using tp::tanda::CompositionNode;
using tp::tanda::Vector2;

LevelUpNotice& LevelUpNotice::GetInstance(void)
{
    static LevelUpNotice s_Instance;

    return s_Instance;
}

void LevelUpNotice::SetFiles(const tp::res::ResourcePack& Pack, const UiFont& Font) noexcept
{
    m_pPack = &Pack;
    m_pFont = &Font;
}

void LevelUpNotice::Finalize(void) noexcept
{
    m_Root.reset();
    m_pPack = nullptr;
    m_pFont = nullptr;
}

bool LevelUpNotice::LooksFromAbove(void) noexcept
{
    static constexpr float kSteep = -0.8f; // 0x140B77020

    return CameraManager::GetInstance().GetMatrix().GetColumn(tp::K_MATH::kForwardColumn).m_Y < kSteep;
}

void LevelUpNotice::Show(int32_t Level)
{
    static constexpr int32_t kLastLevel = 98;
    static constexpr int32_t kText = 3250013;

    if (m_pPack == nullptr || Level < 0 || Level > kLastLevel)
    {
        return;
    }

    m_Root = CompositionNode::Create(*m_pPack, "level_up.tanda", "level_up");

    if (!m_Root)
    {
        capgras::Log("the sign of a new level cannot be shown");

        return;
    }

    const std::string Text = ExpandTextTags(CTextDataMan::GetInstance().Get(kText));
    m_pFont->SetText(*m_Root, "txt_01", Text);
    m_pFont->SetText(*m_Root, "txt_02", Text);
    m_pFont->SetText(*m_Root, "level_num", std::to_string(Level + 1));

    m_bFromAbove = LooksFromAbove();
    m_bIsInPicture = false;
    m_Root->PlayMarker("open");
}

void LevelUpNotice::Update(float DeltaSeconds)
{
    static constexpr float kAboveWaist = 0.35f; // 0x140ACD6E0
    static constexpr Vector2 kMiddle = { 960.0f, 540.0f }; // of the canvas

    if (!m_Root || CScriptMan::GetInstance().GetPause() != 0)
    {
        return;
    }

    if (const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
    {
        const tp::K_MATH::CVector Height = { 0.0f, m_bFromAbove ? 0.0f : kAboveWaist, 0.0f };
        const std::optional<Vector2> Point = ActionMarkerRings::FindOnCanvas(pPlayer->GetWaist() + Height);
        m_bIsInPicture = Point.has_value();

        if (Point)
        {
            m_Root->SetOffset({ Point->m_X - kMiddle.m_X, Point->m_Y - kMiddle.m_Y });
        }
    }

    if (m_Root->IsAtMarker("show"))
    {
        m_Root->PlayMarker(m_bFromAbove ? "top_close" : "close");
    }

    m_Root->UpdateTree(DeltaSeconds);

    if (m_Root->IsAtMarker("hide"))
    {
        m_Root.reset();
    }
}

const CompositionNode* LevelUpNotice::GetRoot(void) const noexcept
{
    return m_bIsInPicture ? m_Root.get() : nullptr;
}
