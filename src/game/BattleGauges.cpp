#include "game/BattleGauges.h"

#include "capgras/Log.h"
#include "game/CPlayerParam.h"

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

    const CPlayerParam& Player = CPlayerParam::GetPlayed();
    const float LevelShare = static_cast<float>(Player.GetLevel()) / kLastLevel;
    const float LifeShare = static_cast<float>(Player.GetLife()) / static_cast<float>(Player.GetMaxLife());
    const CActor* const pBoss = CActor::Find(m_Boss);

    // What a magic in preparation has reserved goes off here in retail (0x1400B6410, read).
    const float MagicShare = Player.GetMaxMagic() > 0.0f ? Player.GetMagic() / Player.GetMaxMagic() : 0.0f;

    m_PlayerLife.Update(DeltaSeconds, LifeShare, LevelShare);
    m_PlayerMagic.Update(DeltaSeconds, MagicShare, LevelShare);
    m_BossLife.Update(DeltaSeconds, pBoss != nullptr ? pBoss->GetLifeShare() : kFullShare, kFullShare);
}

std::array<const tp::tanda::CompositionNode*, BattleGauges::kGaugeCount> BattleGauges::GetRoots(void) const noexcept
{
    return { m_PlayerLife.GetWidget().GetRoot(), m_PlayerMagic.GetWidget().GetRoot(), m_BossLife.GetWidget().GetRoot() };
}
