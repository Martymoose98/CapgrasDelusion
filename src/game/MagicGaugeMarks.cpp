#include "game/MagicGaugeMarks.h"

using snow::Wish;

/** @brief Whether a mark is on the bar and among those of the steps: the last ones are. */
static bool IsSeen(size_t Index, int32_t Steps, float Place) noexcept
{
    return Place > 0.0f && static_cast<int32_t>(Index) >= static_cast<int32_t>(MagicGaugeMarks::kCount) - Steps;
}

void MagicGaugeMarks::PlaceSteps(const State& Now) noexcept
{
    const float Rest = (Now.m_Power - Now.m_SetAside) / Now.m_MostPower * Now.m_Length;
    const float Step = Now.m_StepCost / Now.m_MostPower * Now.m_Length;

    for (size_t Index = 0; Index < kCount; ++Index)
    {
        m_Places[Index] = Rest - Step * static_cast<float>(kCount - 1 - Index);
        m_Marks[Index] = IsSeen(Index, Now.m_Steps, m_Places[Index]) ? std::optional(m_Places[Index]) : std::nullopt;
    }

    m_Which = Now.m_Last;
    m_CostOfWhich = Now.m_Cost;
    m_PowerBefore = Now.m_Power / Now.m_MostPower * Now.m_Length;
}

void MagicGaugeMarks::PlaceCost(const State& Now) noexcept
{
    m_Marks = {};
    m_Places = {};

    if (!IsBlast(Now.m_Last))
    {
        m_Which = Now.m_Last;
        m_CostOfWhich = Now.m_Cost;
    }

    if (m_Which != Wish::None)
    {
        m_Places[0] = m_CostOfWhich / Now.m_MostPower * Now.m_Length;
        m_Marks[0] = m_Places[0];
    }
}

void MagicGaugeMarks::Update(const State& Now) noexcept
{
    if (Now.m_MostPower <= 0.0f)
    {
        return;
    }

    // Retail also counts three more magics as without steps, two of them only while something of theirs is there (0x1406BF490, 0x1406BF4D0).
    const bool HasSteps = Now.m_Steps > 0 && !IsBlast(Now.m_Last);
    const bool IsNewMagic = Now.m_Last != Wish::None && !IsBlast(Now.m_Last) && Now.m_Last != m_Which;

    if (Now.m_bIsNewLength || IsNewMagic || HasSteps != m_bHasSteps)
    {
        HasSteps ? PlaceSteps(Now) : PlaceCost(Now);
        m_bHasSteps = HasSteps;
    }

    const float Power = Now.m_Power / Now.m_MostPower * Now.m_Length;
    const float Rise = Power - m_PowerBefore;

    // Power that comes back meanwhile takes the marks along.
    if (!m_bHasSteps || Rise <= 0.0f)
    {
        return;
    }

    m_PowerBefore = Power;

    for (size_t Index = 0; Index < kCount; ++Index)
    {
        m_Places[Index] += Rise;

        if (m_Marks[Index] || IsSeen(Index, Now.m_Steps, m_Places[Index]))
        {
            m_Marks[Index] = m_Places[Index];
        }
    }
}
