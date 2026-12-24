#include "game/BattleGaugeWidget.h"

#include <algorithm>
#include <string>

#include "capgras/Log.h"

using tp::tanda::CompositionNode;

static constexpr const char* kFileName = "battle.tanda";

const BattleGaugeWidget::Layers BattleGaugeWidget::kPlayerLife = {
    "player_life", "player_life_max", "player_life_status", "player_life_recovery",
    "recovery_hp", "ins_00_bar",      "ins_01_bar",         "ins_02_bar",           false,
};

const BattleGaugeWidget::Layers BattleGaugeWidget::kPlayerMagic = {
    "player_magic", "player_magic_max", "player_magic_status", "player_magic_recovery",
    "recovery_mp",  "ins_00_bar",       "ins_02_bar",          "ins_01_bar",            true,
};

const BattleGaugeWidget::Layers BattleGaugeWidget::kBossLife = {
    "boss_life",     "boss_life_max", "boss_life_status", "boss_life_recovery",
    "recovery_boss", "ins_00_bar",    "ins_01_bar",       "ins_02_bar",         false,
};

void GaugeMotion::Update(float DeltaSeconds) noexcept
{
    if (m_From == m_To)
    {
        m_Value = m_From;
        return;
    }

    m_Seconds += DeltaSeconds;

    if (m_Seconds <= m_Start)
    {
        m_Value = m_From;
        return;
    }

    m_Value = m_Seconds >= m_End ? m_To : m_From + (m_To - m_From) * (m_Seconds - m_Start) / (m_End - m_Start);
}

void BattleGaugeWidget::SetFiles(const tp::res::ResourcePack& Pack, const Layers& Names)
{
    m_Root = CompositionNode::Create(Pack, kFileName, Names.m_pComposition);

    if (!m_Root)
    {
        return;
    }

    const auto FindIn = [](const CompositionNode* pOwner, const char* pName)
    { return pOwner != nullptr ? pOwner->FindComposition(pName) : nullptr; };

    m_pLength = FindIn(m_Root.get(), Names.m_pLength);
    m_pStatus = FindIn(m_pLength, Names.m_pStatus);
    m_pRecovery = FindIn(m_pLength, Names.m_pRecovery);
    m_pBars = { FindIn(m_pStatus, Names.m_pBar), FindIn(m_pStatus, Names.m_pSecondBar), FindIn(m_pRecovery, Names.m_pRecoveryBar) };
    m_pLag = FindIn(m_pStatus, Names.m_pLag);

    for (size_t Index = 0; Names.m_bHasMarks && Index < m_pMarks.size(); ++Index)
    {
        m_pMarks[Index] = FindIn(m_pStatus, ("line_0" + std::to_string(Index + 1)).c_str());

        // Its picture has a flash of its own, which would repeat, too. What plays that in retail was not seen.
        if (CompositionNode* const pPicture = FindIn(m_pMarks[Index], "line"))
        {
            pPicture->PlayMarker("normal");
        }
    }

    const bool HasBars = std::all_of(m_pBars.begin(), m_pBars.end(), [](const CompositionNode* pBar) { return pBar != nullptr; });

    if (!HasBars || m_pLag == nullptr)
    {
        capgras::Log("the gauge %s has not all of its layers", Names.m_pComposition);
        Finalize();

        return;
    }

    m_Root->PlayMarker("hide");

    // Without a marker all of it would repeat, with the flash of a recovery every ten seconds.
    m_pRecovery->PlayMarker("none");
}

void BattleGaugeWidget::Finalize(void) noexcept
{
    m_Root.reset();
    m_pBars = {};
    m_pMarks = {};
    m_pLag = nullptr;
    m_pLength = nullptr;
    m_pStatus = nullptr;
    m_pRecovery = nullptr;
}

void BattleGaugeWidget::Open(void)
{
    m_Bar.m_From = 1.0f;
    m_Bar.m_To = 1.0f;

    if (!m_Root)
    {
        return;
    }

    if (!m_Root->IsAtMarker("show"))
    {
        m_Root->PlayMarker("open");
    }

    m_pStatus->PlayMarker("fine");
}

void BattleGaugeWidget::Close(void)
{
    if (IsOpen())
    {
        m_Root->PlayMarker("close");
    }
}

bool BattleGaugeWidget::IsOpen(void) const noexcept
{
    return m_Root && !m_Root->IsAtMarker("hide");
}

void BattleGaugeWidget::Update(float DeltaSeconds)
{
    m_Bar.Update(DeltaSeconds);
    m_Lag.Update(DeltaSeconds);

    if (!m_Root)
    {
        return;
    }

    if (m_bWaitsForFine && !IsInDamage())
    {
        PlayFine();
    }

    if (m_bWaitsForDanger && !IsInDamage())
    {
        PlayDanger();
    }

    for (CompositionNode* const pBar : m_pBars)
    {
        pBar->SetTimeShare(m_Bar.m_Value);
    }

    // A mark goes along the bar with its time, and by itself it would wander.
    for (size_t Index = 0; Index < m_pMarks.size(); ++Index)
    {
        if (CompositionNode* const pMark = m_pMarks[Index])
        {
            pMark->SetVisible(m_Marks[Index].has_value());
            pMark->SetTimeShare(m_Marks[Index].value_or(0.0f));
        }
    }

    m_pLag->SetTimeShare(m_Lag.m_Value);
    m_pLength->SetTimeShare(m_Length);
    m_Root->UpdateTree(DeltaSeconds);
}

void BattleGaugeWidget::PlayFine(void)
{
    m_bWaitsForFine = IsInDamage();

    if (!m_bWaitsForFine && m_pStatus != nullptr)
    {
        m_pStatus->PlayMarker("fine");
    }
}

void BattleGaugeWidget::PlayDanger(void)
{
    m_bWaitsForDanger = IsInDamage();

    if (!m_bWaitsForDanger && m_pStatus != nullptr)
    {
        m_pStatus->PlayMarker("danger", true);
    }
}

void BattleGaugeWidget::PlayDamage(void)
{
    if (m_pStatus != nullptr)
    {
        m_pStatus->PlayMarker("damage", true);
    }
}

void BattleGaugeWidget::PlayRecovery(void)
{
    if (m_pRecovery != nullptr)
    {
        m_pRecovery->PlayMarker("recovery");
    }
}

bool BattleGaugeWidget::IsInDamage(void) const noexcept
{
    return m_pStatus != nullptr && m_pStatus->IsAtMarker("damage");
}

bool BattleGaugeWidget::IsInDanger(void) const noexcept
{
    return m_pStatus != nullptr && m_pStatus->IsAtMarker("danger");
}

bool BattleGaugeWidget::IsRecovering(void) const noexcept
{
    return m_pRecovery != nullptr && m_pRecovery->IsAtMarker("recovery");
}
