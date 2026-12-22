#include "libtp/rs/DynamicResolution.h"

#include <algorithm>

namespace tp::rs
{

static constexpr float kLeastScale = 0.1f;

DynamicResolutionSettings DynamicResolutionSettings::Make(bool IsEnabled, float LeastScale, float GreatestScale, float TargetFps) noexcept
{
    const float Least = std::clamp(LeastScale, kLeastScale, 1.0f);

    return { IsEnabled, Least, std::clamp(GreatestScale, Least, 1.0f), std::clamp(TargetFps, kLeastFps, kGreatestFps) };
}

float DynamicResolutionSettings::GetScale(float Factor) const noexcept
{
    if (!m_bIsEnabled)
    {
        return 1.0f;
    }

    const float Least = std::clamp(m_LeastScale, kLeastScale, 1.0f);
    const float Greatest = std::max(std::min(m_GreatestScale, 1.0f), Least);

    return Least + (Greatest - Least) * Factor;
}

float DefaultDynamicResolutionFrameDeltaTimeErrorEvaluator::Evaluate(const DynamicResolutionSample& Sample) const noexcept
{
    static constexpr float kUsPerSecond = 1000000.0f;
    static constexpr double kMsPerUs = 0.001;

    return static_cast<float>((static_cast<double>(Sample.m_GpuTimeUs) - 1.0f / Sample.m_TargetFps * kUsPerSecond) * kMsPerUs);
}

void DynamicResolutionController::PushSample(const DynamicResolutionSample& Sample) noexcept
{
    m_Last = Sample;
    m_bHasNewSample = true;
}

float DynamicResolutionController::Update(void) noexcept
{
    static constexpr float kGrowthPerSecond = 0.5f;

    if (m_bHasNewSample)
    {
        const bool IsLate = m_pEvaluator->Evaluate(m_Last) > 0.0f;
        m_bHasNewSample = false;
        m_Factor = IsLate ? 0.0f : std::clamp(m_Factor + kGrowthPerSecond / m_Last.m_TargetFps, 0.0f, 1.0f);
        m_Last.m_Factor = m_Factor;
    }

    return m_Factor;
}

} // namespace tp::rs
