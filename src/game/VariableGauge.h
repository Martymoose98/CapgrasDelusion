#pragma once

#include "game/BattleGaugeWidget.h"

/**
 * @brief A gauge that follows a value: a bar that shows it, and one behind it that shows for a moment what was lost. In retail a line of
 * classes, CBaseGauge and CVariableBaseGauge with CNierLifeGauge, CNierMagicGauge and CBossLifeGauge at the end (names from RTTI); what
 * they do differently is in the numbers here.
 */
class VariableGauge
{
public:
    struct Spec
    {
        float m_RiseSeconds;  // +0x2C: for a whole bar
        float m_LagDelay;     // +0x5C: before the bar behind follows
        float m_LagSeconds;   // +0x60: for a whole bar
        float m_Danger;       // +0x78: from this share down; below 0 there is none
        float m_LeastLength;  // +0x8C: of the whole bar, at the first level
        bool m_IsLife;        // whether blows and recovery show
    };

    static const Spec kPlayerLife;
    static const Spec kPlayerMagic;
    static const Spec kBossLife;

    explicit VariableGauge(const Spec& Kind) noexcept : m_Spec(Kind) {}

    void SetFiles(const tp::res::ResourcePack& Pack, const BattleGaugeWidget::Layers& Names) { m_Widget.SetFiles(Pack, Names); }
    void Finalize(void) noexcept { m_Widget.Finalize(); }

    /** @brief The value is there at once. An open one stays as it is. 0x1400CD2A0 and 0x1400BE5A0 (read). */
    void Open(void);
    void Close(void);

    /** @brief How long the whole bar is at a level, 1 for the longest. In 0x1400B5E40 (read). */
    float GetLengthFor(float LevelShare) const noexcept;

    /**
     * @brief One frame. 0x1400B6EF0 with 0x1400B5E40 and 0x1400B7F70 (read).
     * @param Share what is left, 0 to 1
     * @param LevelShare how far the player's level is, 0 to 1: with it the whole bar grows
     */
    void Update(float DeltaSeconds, float Share, float LevelShare);

    BattleGaugeWidget& GetWidget(void) noexcept { return m_Widget; }
    const BattleGaugeWidget& GetWidget(void) const noexcept { return m_Widget; }
    float GetLength(void) const noexcept { return m_Length; }

private:
    void Set(float Share, bool AtOnce) noexcept;
    void FollowLoss(void) noexcept;
    void ShowChange(float OldShare, bool HasGrown);
    void ShowState(void);
    bool IsInDanger(void) const noexcept { return m_Share <= m_Spec.m_Danger; }

    const Spec& m_Spec;
    BattleGaugeWidget m_Widget;    // +0x68
    float m_Length = 1.0f;         // +0x3C
    float m_Share = 1.0f;          // +0x40
    bool m_bIsOpen = false;        // +0x08
    bool m_bIsNew = false;         // +0x65: just opened
    bool m_bAwaitsDamage = false;  // +0xCC: after it the state shows again
    bool m_bAwaitsRecovery = false; // +0xCD
};
