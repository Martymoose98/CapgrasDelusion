#pragma once

#include <cstdint>
#include <optional>

/** @brief The shapes of fades, as the banks number them. */
enum class AkCurveInterpolation : uint8_t
{
    Log3 = 0,
    Sine = 1,
    Log1 = 2,
    InvSCurve = 3,
    Linear = 4,
    SCurve = 5,
    Exp1 = 6,
    SineRecip = 7,
    Exp3 = 8,
};

/** @brief Where a fade from one value to another is at Progress, 0 to 1. 0x140A05E40 (read), with its polynomials. */
float AkInterpolate(float Progress, float From, float To, AkCurveInterpolation Curve) noexcept;

/**
 * @brief A value that can move to another one over time. After Wwise's class of that name (0x140A05BC0, 0x140A05A40, 0x1409B48F0, read).
 *
 * Differs from retail on purpose: there a manager moves every running fade on once per tick and tells who waits for it. Ours is a part of
 * what it moves, and is asked for its value.
 */
class CAkTransition
{
public:
    /** @brief A volume in decibels is faded as a factor. */
    enum class Domain : uint8_t
    {
        Linear,
        Decibels,
        Unmirrored, // like Linear, but a first fade keeps its curve on the way down
    };

    explicit CAkTransition(float Value, Domain Kind = Domain::Linear) noexcept : m_From(Value), m_To(Value), m_Domain(Kind) {}

    /**
     * @brief From where it is now. A fade that goes down takes the mirrored curve. With no time it is there at once.
     *
     * In every step the fades are moved on after the messages and before anything is played, to the next tick (0x140990860, read). One that
     * is started later in the step stays where it is until the next one, but counts from its start.
     *
     * @param Tick when it starts
     * @param FadeTick how far the fades have been moved on: Tick, or the one after it
     */
    void Start(float To, uint32_t Milliseconds, AkCurveInterpolation Curve, uint32_t Tick, uint32_t FadeTick) noexcept;
    void Start(float To, uint32_t Milliseconds, AkCurveInterpolation Curve, uint32_t Tick) noexcept
    {
        Start(To, Milliseconds, Curve, Tick, Tick);
    }

    /** @brief The same, but a fade that is on its way there already does not take longer because of it. */
    void StartOrHasten(float To, uint32_t Milliseconds, AkCurveInterpolation Curve, uint32_t Tick, uint32_t FadeTick) noexcept;
    void StartOrHasten(float To, uint32_t Milliseconds, AkCurveInterpolation Curve, uint32_t Tick) noexcept
    {
        StartOrHasten(To, Milliseconds, Curve, Tick, Tick);
    }

    /** @brief Lets the fade begin that much later, or with a negative number, as if it had begun earlier. */
    void Delay(int32_t Ticks) noexcept { m_StartTick += static_cast<uint32_t>(Ticks); }

    float GetValue(uint32_t Tick) const noexcept;
    float GetTarget(void) const noexcept { return m_To; }
    bool IsRunning(uint32_t Tick) const noexcept
    {
        return m_TickCount != 0 && (IsHeld(Tick) || GetElapsed(Tick) < static_cast<int64_t>(m_TickCount));
    }

private:
    bool IsHeld(uint32_t Tick) const noexcept { return m_HeldTick == Tick; }

    /** @brief Negative for what has not begun. */
    int64_t GetElapsed(uint32_t Tick) const noexcept { return static_cast<int32_t>(Tick - m_StartTick); }

    float m_From;
    float m_To;
    uint32_t m_StartTick = 0;
    uint32_t m_TickCount = 0;
    std::optional<uint32_t> m_HeldTick; // it came too late to move in this one
    AkCurveInterpolation m_Curve = AkCurveInterpolation::Linear;
    Domain m_Domain;
};

/** @brief Between a volume in decibels and a factor. Retail's are quick approximations; ours are exact. */
float AkDecibelsToGain(float Decibels) noexcept;
float AkGainToDecibels(float Gain) noexcept;
