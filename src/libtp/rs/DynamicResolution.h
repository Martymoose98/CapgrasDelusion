#pragma once

#include <cstdint>

namespace tp::rs
{

/** @brief The player's option for it, as SystemSaveData::Apply hands it to System: on or off, 0.75 to 1 at 60 pictures a second. */
struct DynamicResolutionSettings
{
    static constexpr float kLeastFps = 30.0f;
    static constexpr float kGreatestFps = 60.0f;

    bool m_bIsEnabled = false; // the initial values are System's own, 0x1407E3809 (read)
    float m_LeastScale = 0.75f;
    float m_GreatestScale = 1.0f;
    float m_TargetFps = kGreatestFps;

    /** @brief A tenth at least, the whole at most, and 30 to 60 pictures a second. 0x1407EAC20 (read). */
    static DynamicResolutionSettings Make(bool IsEnabled, float LeastScale, float GreatestScale, float TargetFps) noexcept;

    /** @brief The part of the width and the height that is drawn, for an answer of the controller. In 0x1407EEA08 (read). */
    float GetScale(float Factor) const noexcept;
};

/** @brief What a frame took. */
struct DynamicResolutionSample
{
    int64_t m_GpuTimeUs = 0;
    float m_CpuSeconds = 0.0f; // nothing reads it
    float m_Factor = 1.0f;     // what Update has answered to it
    float m_TargetFps = DynamicResolutionSettings::kGreatestFps;
};

/** @brief How far a frame is over its time. Both names from RTTI. */
class IDynamicResolutionFrameDeltaTimeErrorEvaluator
{
public:
    virtual ~IDynamicResolutionFrameDeltaTimeErrorEvaluator(void) = default;

    /** @brief In milliseconds; below 0 there is time left. Slot 1. */
    virtual float Evaluate(const DynamicResolutionSample& Sample) const noexcept = 0;
};

class DefaultDynamicResolutionFrameDeltaTimeErrorEvaluator final : public IDynamicResolutionFrameDeltaTimeErrorEvaluator
{
public:
    float Evaluate(const DynamicResolutionSample& Sample) const noexcept override; // 0x1408CA5A0 (read)
};

/**
 * @brief Decides from frame to frame how much of the picture is drawn. Class name from RTTI (vtable 0x140D05620). Retail keeps the last 32
 * samples in a ring; it only ever looks at the last one, and ours only has that.
 */
class DynamicResolutionController
{
public:
    /** @param Evaluator has to outlive the object. */
    explicit DynamicResolutionController(const IDynamicResolutionFrameDeltaTimeErrorEvaluator& Evaluator) noexcept : m_pEvaluator(&Evaluator)
    {}

    void PushSample(const DynamicResolutionSample& Sample) noexcept; // 0x1408CA6C0 (read)

    /**
     * @brief From 0, the least resolution, to 1, the greatest. One frame that is too late brings it to 0 at once; from there it takes two
     * seconds back to 1. Without a new sample it stays as it is. 0x1408CA710 (read).
     */
    float Update(void) noexcept;

private:
    const IDynamicResolutionFrameDeltaTimeErrorEvaluator* m_pEvaluator;
    DynamicResolutionSample m_Last;
    bool m_bHasNewSample = false;
    float m_Factor = 1.0f;
};

} // namespace tp::rs
