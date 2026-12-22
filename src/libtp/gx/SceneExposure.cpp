#include "libtp/gx/SceneExposure.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace tp::gx
{

// No setting goes beyond these. 0x1408935E0 (read).
static constexpr float kDarkestEv = -5.0f;
static constexpr float kBrightestEv = 20.0f;

std::optional<float> SceneExposure::GetMeasuredEv(void) const noexcept
{
    if (!m_bHasMeasured)
    {
        return std::nullopt;
    }

    return std::accumulate(m_Measured.begin(), m_Measured.end(), 0.0f) / static_cast<float>(kMeanOf);
}

void SceneExposure::Update(std::optional<float> MeasuredEv, float DeltaSeconds) noexcept
{
    const bool IsReset = m_bIsReset;
    const float Least = std::clamp(m_Settings.m_LeastEv, kDarkestEv, kBrightestEv);
    const float Greatest = std::clamp(m_Settings.m_GreatestEv, kDarkestEv, kBrightestEv);
    m_bIsReset = false;

    // A fixed exposure counts as measured too, in every frame: 0x1407DFD70 runs for each node, whether its settings changed or not.
    if (!m_Settings.m_bIsAutomatic || (IsReset && MeasuredEv))
    {
        m_Ev = m_Settings.m_bIsAutomatic ? *MeasuredEv : m_Settings.m_ManualEv;
        m_Measured.fill(m_Ev);
    }

    if (MeasuredEv)
    {
        std::rotate(m_Measured.begin(), m_Measured.end() - 1, m_Measured.end());
        m_Measured.front() = *MeasuredEv;
        m_bHasMeasured = true;
    }

    if (!m_Settings.m_bIsAutomatic)
    {
        return;
    }

    if (const std::optional<float> Mean = GetMeasuredEv())
    {
        const float Way = 1.0f - std::exp(-std::max(DeltaSeconds * m_Settings.m_Speed, 0.0f));
        m_Ev += Way * (*Mean - m_Settings.m_Compensation - m_Ev);
    }
    else if (IsReset)
    {
        m_Ev = (Least + Greatest) / 2.0f;
    }

    m_Ev = std::min(std::max(m_Ev, Least), Greatest);
}

} // namespace tp::gx
