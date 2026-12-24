#pragma once

#include <array>
#include <memory>

#include "game/MagicGaugeMarks.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"

/** @brief How a bar goes from one length to another. The names are ours; 0x38 bytes in the widget, with the layers it moves. */
struct GaugeMotion
{
    float m_Value = 0.0f;   // +0x14: the length now, 1 for the longest bar there is
    float m_From = 0.0f;    // +0x1C
    float m_To = 0.0f;      // +0x20
    float m_Start = 0.0f;   // +0x24: until then it waits, in seconds
    float m_End = 0.0f;     // +0x28
    float m_Seconds = 0.0f; // +0x30

    /** @brief 0x140438350 (read). */
    void Update(float DeltaSeconds) noexcept;
};

/**
 * @brief The picture of one gauge. Class name from RTTI (vtable 0x140BAF480), of which there is one for the player's life
 * (BattlePlayerLifeWidget), one for the magic and one for a boss. A bar is a composition of ten seconds, whose time is the length.
 * Not built: the ones of the digital world.
 */
class BattleGaugeWidget
{
public:
    static constexpr const char* kPackName = "ui/tanda/battle/battle";

    /** @brief The layers behind the names that the widget has for them, out of its parameter file. */
    struct Layers
    {
        const char* m_pComposition;
        const char* m_pLength;      // "gauge_size_control"
        const char* m_pStatus;      // "damage_anim_control", in the one before
        const char* m_pRecovery;    // "recovery_anim_control", beside it
        const char* m_pRecoveryBar; // the third "gauge"
        const char* m_pBar;         // the first
        const char* m_pSecondBar;
        const char* m_pLag;         // "lag_gauge"
        bool m_bHasMarks;           // "line", eight of them
    };

    static const Layers kPlayerLife;
    static const Layers kPlayerMagic;
    static const Layers kBossLife;

    void SetFiles(const tp::res::ResourcePack& Pack, const Layers& Names);
    void Finalize(void) noexcept;

    /** @brief Null while nothing of it is to be seen. */
    const tp::tanda::CompositionNode* GetRoot(void) const noexcept { return m_bIsShown && IsOpen() ? m_Root.get() : nullptr; }

    /** @brief 0x140437E10 (read). */
    void Open(void);
    void Close(void);
    bool IsOpen(void) const noexcept;

    /** @brief 0x140433330 (read): it goes on unseen. */
    void SetShown(bool IsShown) noexcept { m_bIsShown = IsShown; }

    /** @brief 0x1404382E0 (read). */
    void Update(float DeltaSeconds);

    /** @brief How long the whole bar is, 1 for the longest. 0x140438190 (read). */
    void SetLength(float Length) noexcept { m_Length = Length; }

    /** @brief What the bar shows now, 1 for a full one. 0x1404376F0 with what its callers make of it (read). */
    float GetShare(void) const noexcept { return m_Bar.m_Value / m_Length; }

    /** @brief Where the marks are, 1 for the end of the longest bar. 0x1404381A0 and 0x1404381C0 (read). */
    void SetMarks(const MagicGaugeMarks::Marks& Marks) noexcept { m_Marks = Marks; }

    GaugeMotion& GetBar(void) noexcept { return m_Bar; }
    GaugeMotion& GetLag(void) noexcept { return m_Lag; }

    /** @brief Both wait for the end of a blow. 0x140438070 and 0x140437F90 (read). */
    void PlayFine(void);
    void PlayDanger(void);

    /** @brief 0x140437F50 and 0x140438150 (read). */
    void PlayDamage(void);
    void PlayRecovery(void);

    bool IsInDamage(void) const noexcept;
    bool IsInDanger(void) const noexcept;
    bool IsRecovering(void) const noexcept;

private:
    static constexpr size_t kBarCount = 3;

    std::unique_ptr<tp::tanda::CompositionNode> m_Root;
    std::array<tp::tanda::CompositionNode*, kBarCount> m_pBars = {};
    std::array<tp::tanda::CompositionNode*, MagicGaugeMarks::kCount> m_pMarks = {}; // +0x138
    MagicGaugeMarks::Marks m_Marks;
    tp::tanda::CompositionNode* m_pLag = nullptr;
    tp::tanda::CompositionNode* m_pLength = nullptr;
    tp::tanda::CompositionNode* m_pStatus = nullptr;
    tp::tanda::CompositionNode* m_pRecovery = nullptr;
    GaugeMotion m_Bar;                 // +0x80
    GaugeMotion m_Lag;                 // +0xB8
    float m_Length = 1.0f;             // +0x104
    bool m_bWaitsForFine = false;      // +0x130
    bool m_bWaitsForDanger = false;    // +0x131
    bool m_bIsShown = true;
};
