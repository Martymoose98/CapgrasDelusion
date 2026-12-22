#pragma once

#include <array>
#include <optional>

namespace tp::gx
{

/** @brief How bright the pictures of a scene are to be taken. Exposure values; see LightUnits.h. */
struct ExposureSettings
{
    bool m_bIsAutomatic = false;
    float m_LeastEv = -5.0f;
    float m_GreatestEv = 17.0f;
    float m_Compensation = 0.0f; // taken off what the picture asks for
    float m_Speed = 1.0f;        // the rest of the way shrinks to 1 / e in 1 / m_Speed seconds
    float m_ManualEv = 15.0f;    // when it is not automatic
};

/**
 * @brief The exposure of a scene: a fixed one, or one that follows the brightness of the pictures, as an eye does. tp::gx::SceneExposure
 * (RTTI, vtable 0x140CE3648). Not built: a curve that shifts the target by the brightness (0x1407DFBE0); no stage has one.
 */
class SceneExposure
{
public:
    void SetSettings(const ExposureSettings& Settings) noexcept { m_Settings = Settings; }

    /** @brief The next Update starts from what the picture asks for, without the way there. 0x1400724A0 (read). */
    void Reset(void) noexcept { m_bIsReset = true; }

    /**
     * @brief One frame. 0x1407DFCA0 with 0x1408935E0 (read), and 0x1407DFD70 for a fixed one.
     * @param MeasuredEv what the mean luminance of a picture asks for (LuminanceToEv). Without it an automatic exposure stands still, in
     * the middle of its limits after a Reset; that is ours, retail always has one.
     */
    void Update(std::optional<float> MeasuredEv, float DeltaSeconds) noexcept;

    float GetEv(void) const noexcept { return m_Ev; }

    /**
     * @brief The mean of the last three measured values, which an automatic exposure goes to; under a fixed one two of the three are its
     * own. 0x1407DFE40 (read). None before the first.
     */
    std::optional<float> GetMeasuredEv(void) const noexcept;

private:
    static constexpr size_t kMeanOf = 3;
    static constexpr float kStartEv = 7.0f; // 0x140893340

    ExposureSettings m_Settings;
    float m_Ev = kStartEv;
    std::array<float, kMeanOf> m_Measured = { kStartEv, kStartEv, kStartEv }; // the newest first
    bool m_bHasMeasured = false;
    bool m_bIsReset = true;
};

} // namespace tp::gx
