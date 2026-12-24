#include "game/BattleGauges.h"

#include <utility>

#include "capgras/Log.h"
#include "game/ActorPlayable.h"
#include "game/CPlayerParam.h"
#include "game/PlayableManager.h"

BattleGauges& BattleGauges::GetInstance(void)
{
    static BattleGauges s_Instance;

    return s_Instance;
}

void BattleGauges::SetFiles(const tp::res::ResourcePack& Battle)
{
    m_PlayerLife.SetFiles(Battle, BattleGaugeWidget::kPlayerLife);
    m_PlayerMagic.SetFiles(Battle, BattleGaugeWidget::kPlayerMagic);
    m_BossLife.SetFiles(Battle, BattleGaugeWidget::kBossLife);
}

void BattleGauges::Finalize(void) noexcept
{
    m_PlayerLife.Finalize();
    m_PlayerMagic.Finalize();
    m_BossLife.Finalize();
}

void BattleGauges::OpenPlayerMagic(void)
{
    m_PlayerMagic.Open();
}

void BattleGauges::OpenBossLife(const CActor* pBoss)
{
    m_Boss = pBoss != nullptr ? pBoss->GetHandle() : m_Boss;
    m_BossLife.Open();
}

void BattleGauges::SetPlayerShown(bool IsShown) noexcept
{
    m_PlayerLife.GetWidget().SetShown(IsShown);
    m_PlayerMagic.GetWidget().SetShown(IsShown);
}

void BattleGauges::Update(float DeltaSeconds)
{
    static constexpr float kFullShare = 1.0f;
    static constexpr float kLastLevel = 98.0f; // +0x8A of the player's gauges: with it the bar has its full length

    const CPlayerParam& Player = CPlayerParam::GetPlayed();
    const float LevelShare = static_cast<float>(Player.GetLevel()) / kLastLevel;
    const float LifeShare = static_cast<float>(Player.GetLife()) / static_cast<float>(Player.GetMaxLife());
    const CActor* const pBoss = CActor::Find(m_Boss);

    // What a magic in preparation has set aside goes off at once. 0x1400B6410 (read).
    const snow::PlayableManager& Players = snow::PlayableManager::GetInstance();
    const snow::ActorPlayable* const pPlayer = Players.GetPlayer();
    const snow::ActionMagicBase* const pCharged = pPlayer != nullptr ? pPlayer->GetMagic().FindWithSteps() : nullptr;
    const float SetAside = pCharged != nullptr ? pCharged->GetSetAside() : 0.0f;
    const float MagicShare = Player.GetMaxMagic() > 0.0f ? (Player.GetMagic() - SetAside) / Player.GetMaxMagic() : 0.0f;

    m_PlayerLife.Update(DeltaSeconds, LifeShare, LevelShare);
    if (pPlayer != nullptr)
    {
        const snow::MagicSpecPackage* const pMagics = Players.FindMagicSpec();
        const float Length = m_PlayerMagic.GetLengthFor(LevelShare);
        MagicGaugeMarks::State Now;
        Now.m_Last = pPlayer->GetLastMagic();
        Now.m_Cost = pMagics != nullptr && Now.m_Last != snow::Wish::None ? pMagics->GetHead(Now.m_Last).m_Cost : 0.0f;
        Now.m_Power = Player.GetMagic();
        Now.m_MostPower = Player.GetMaxMagic();
        Now.m_SetAside = SetAside;
        Now.m_StepCost = pCharged != nullptr ? pCharged->GetStepCost() : 0.0f;
        Now.m_Steps = pCharged != nullptr ? pCharged->GetMostSteps() : 0;
        Now.m_Length = Length;
        Now.m_bIsNewLength = Length != std::exchange(m_MagicLength, Length);
        m_MagicMarks.Update(Now);
        m_PlayerMagic.GetWidget().SetMarks(m_MagicMarks.Get());
    }

    m_PlayerMagic.Update(DeltaSeconds, MagicShare, LevelShare);
    m_BossLife.Update(DeltaSeconds, pBoss != nullptr ? pBoss->GetLifeShare() : kFullShare, kFullShare);
}

std::array<const tp::tanda::CompositionNode*, BattleGauges::kGaugeCount> BattleGauges::GetRoots(void) const noexcept
{
    return { m_PlayerLife.GetWidget().GetRoot(), m_PlayerMagic.GetWidget().GetRoot(), m_BossLife.GetWidget().GetRoot() };
}
