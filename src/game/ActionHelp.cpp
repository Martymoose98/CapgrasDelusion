#include "game/ActionHelp.h"

#include "capgras/Log.h"
#include "game/ActionTargetMarkers.h"
#include "game/ActionTargets.h"
#include "game/ActorPlayable.h"
#include "game/ButtonSigns.h"
#include "game/CEventMan.h"
#include "game/CScriptMan.h"
#include "game/GameSaveDataManager.h"
#include "game/InputBindings.h"
#include "game/InputManager.h"
#include "game/PlayableManager.h"
#include "game/TextDataMan.h"
#include "game/TextTags.h"

using tp::tanda::CompositionNode;

static constexpr int32_t kMoveBox = 11000700;

ActionHelp& ActionHelp::GetInstance(void)
{
    static ActionHelp s_Instance;

    return s_Instance;
}

void ActionHelp::SetFiles(const tp::res::ResourcePack& Battle, const UiFont& Font)
{
    m_pFont = &Font;
    m_Root = CompositionNode::Create(Battle, "battle.tanda", "keyhelp_act");

    if (m_Root)
    {
        m_Root->PlayMarker("hide");
    }
}

void ActionHelp::Finalize(void) noexcept
{
    m_Root.reset();
    m_pFont = nullptr;
    m_Text = 0;
}

const CompositionNode* ActionHelp::GetRoot(void) const noexcept
{
    return m_Root && !m_Root->IsAtMarker("hide") ? m_Root.get() : nullptr;
}

/** @brief 0x1406BB7A0 (read) has four answers for hands that are full; only the one for blocks can come here. */
int32_t ActionHelp::FindText(void)
{
    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    if (pPlayer == nullptr || CScriptMan::GetInstance().GetPause() != 0 || CEventMan::GetInstance().IsRunning())
    {
        return 0;
    }

    if (pPlayer->HoldsBox())
    {
        return kMoveBox;
    }

    const ActionTarget* const pTarget = pPlayer->HasFreeHands() ? ActionTargets::GetInstance().GetCurrent() : nullptr;

    return pTarget != nullptr ? ActionTargetMarkers::GetActionText(pTarget->m_Symbol) : 0;
}

/** @brief 0x1400BF250, and for what is moved with the stick or the four keys 0x1400BF7F0 (read). */
std::string ActionHelp::MakeText(void) const
{
    static constexpr uint32_t kFirstOtherKey = 140; // of the signs: the four for walking
    static constexpr uint32_t kWalkKeys = 4;
    static constexpr uint32_t kLeftStick = 8; // its place among the signs of the pad

    const ButtonSigns& Signs = ButtonSigns::GetInstance();
    std::string Text;

    if (m_Text != kMoveBox)
    {
        ButtonSigns::Append(Text, Signs.GetSignOfAction(static_cast<size_t>(InputAction::Use)));
    }
    else if (m_bIsForPad)
    {
        const SystemSaveData* const pSettings = GameSaveDataManager::GetInstance().GetSystemData();
        const bool IsExchanged = pSettings != nullptr && pSettings->m_ExchangesSticks != 0;
        ButtonSigns::Append(Text, Signs.GetSignOfPlace(kLeftStick + (IsExchanged ? 1 : 0)));
    }
    else
    {
        for (uint32_t Key = 0; Key < kWalkKeys; ++Key)
        {
            ButtonSigns::Append(Text, kFirstOtherKey + Key);
        }
    }

    return Text + ExpandTextTags(CTextDataMan::GetInstance().Get(m_Text)) + " ";
}

void ActionHelp::Update(float DeltaSeconds)
{
    if (!m_Root)
    {
        return;
    }

    const int32_t Wanted = FindText();
    const bool IsForPad = InputManager::GetInstance().IsPadInUse();

    if (Wanted != 0 && (Wanted != m_Text || IsForPad != m_bIsForPad))
    {
        const CompositionNode* const pGroup = m_Root->FindComposition("keyhelp_group");
        m_bIsForPad = IsForPad;
        m_Text = Wanted;

        if (pGroup == nullptr || !m_pFont->SetText(*pGroup, "keyhelp_txt", MakeText()))
        {
            capgras::Log("what the button does cannot be shown");
        }

        m_Root->PlayMarker("open");
    }
    else if (Wanted == 0 && m_Text != 0)
    {
        m_Text = 0;
        m_Root->PlayMarker("close");
    }

    m_Root->UpdateTree(DeltaSeconds);
}
