#pragma once

#include <array>

#include "game/CActor.h"
#include "game/MagicGaugeMarks.h"
#include "game/VariableGauge.h"

/**
 * @brief The gauges over a map: the player's life and magic, and the life of a boss. A part of the object at 0x14277E230, whose name is
 * not known; the name is ours. Not built: those of single enemies, of friends and of a fish.
 */
class BattleGauges
{
public:
    static BattleGauges& GetInstance(void);

    void SetFiles(const tp::res::ResourcePack& Battle);
    void Finalize(void) noexcept;

    /** @brief 0x1400CD2A0 and 0x1400CC860 (read). */
    void OpenPlayerLife(void) { m_PlayerLife.Open(); }
    void ClosePlayerLife(void) { m_PlayerLife.Close(); }

    /** @brief 0x1400CD2E0 and 0x1400CC8A0 (read). */
    void OpenPlayerMagic(void);
    void ClosePlayerMagic(void) { m_PlayerMagic.Close(); }

    /** @brief 0x1400CCE70, 0x1400CDB10 and 0x1400CC340 (read). Without an actor the one from before stays. */
    void OpenBossLife(const CActor* pBoss);
    void CloseBossLife(void) { m_BossLife.Close(); }

    /** @brief The player's two, which go on unseen. 0x140706550 (read); that the boss's is not among them is inferred from the name. */
    void SetPlayerShown(bool IsShown) noexcept;

    void Update(float DeltaSeconds);

    static constexpr size_t kGaugeCount = 3;

    /** @brief Null for those that are not to be seen. */
    std::array<const tp::tanda::CompositionNode*, kGaugeCount> GetRoots(void) const noexcept;

private:
    BattleGauges(void) = default;

    VariableGauge m_PlayerLife = VariableGauge(VariableGauge::kPlayerLife);    // +0x008
    VariableGauge m_PlayerMagic = VariableGauge(VariableGauge::kPlayerMagic);  // +0x100
    VariableGauge m_BossLife = VariableGauge(VariableGauge::kBossLife);        // +0x288
    MagicGaugeMarks m_MagicMarks;
    float m_MagicLength = 0.0f;
    CActor::Handle m_Boss;                                                     // +0x2F8
};
