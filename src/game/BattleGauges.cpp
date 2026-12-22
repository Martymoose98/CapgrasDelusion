#include "game/BattleGauges.h"

#include "capgras/Log.h"
#include "game/GameProgress.h"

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
    capgras::NotBuilt(0x1400B6410, "how much magic power is left: the gauge is full");
    capgras::NotBuilt(0x1400B7930, "the marks on the magic's gauge: what the chosen magic costs");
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

    const GameProgress& Progress = GameProgress::GetInstance();
    const float LevelShare = static_cast<float>(Progress.GetLevel()) / kLastLevel;
    const float LifeShare = static_cast<float>(Progress.GetLife()) / static_cast<float>(Progress.GetMaxLife());
    const CActor* const pBoss = CActor::Find(m_Boss);

    m_PlayerLife.Update(DeltaSeconds, LifeShare, LevelShare);
    m_PlayerMagic.Update(DeltaSeconds, kFullShare, LevelShare);
    m_BossLife.Update(DeltaSeconds, pBoss != nullptr ? pBoss->GetLifeShare() : kFullShare, kFullShare);
}

std::array<const tp::tanda::CompositionNode*, BattleGauges::kGaugeCount> BattleGauges::GetRoots(void) const noexcept
{
    return { m_PlayerLife.GetWidget().GetRoot(), m_PlayerMagic.GetWidget().GetRoot(), m_BossLife.GetWidget().GetRoot() };
}
