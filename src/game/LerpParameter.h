#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "libtp/mot/Damping.h"

/** @brief How a value goes to its target. 28 bytes in retail, whose code fills them in place; the names are ours. */
struct LerpOption
{
    static constexpr float kAsBefore = -1.0f;

    bool m_bByRate = true;    // or in a given time
    float m_Seconds = 0.0f;   // that time
    float m_Curve = 0.18f;    // 0 to 1: how much it hurries in the middle of it
    float m_HandOver = 0.8f;  // from this part of the time on the rate brings it home
    float m_Rate = kAsBefore; // the share of what is left, in a sixtieth of a second
    float m_Least = kAsBefore;
    float m_Most = kAsBefore;

    /** @brief Whether it goes at all: without a time, or with a rate that is none, the target is reached at once. */
    bool TakesTime(void) const noexcept { return m_bByRate ? m_Rate > 0.0f && m_Rate < 1.0f : m_Seconds > 0.0f; }

    static LerpOption ByRate(float Rate) noexcept
    {
        LerpOption Result;
        Result.m_Rate = Rate;

        return Result;
    }

    static LerpOption InTime(float Seconds, float Curve) noexcept
    {
        static constexpr float kLastRate = 0.1f;

        LerpOption Result = ByRate(kLastRate);
        Result.m_bByRate = false;
        Result.m_Seconds = Seconds;
        Result.m_Curve = Curve;

        return Result;
    }
};

/**
 * @brief A number, or a place, on its way to a target. Class name from RTTI (0x140AF42F0 for float, 0x140C82258 for tp::math::Vec3), where it
 * holds a CDampNo and a CAtanNoSec, too.
 * @tparam IsAngle as lerp_parameter_rad<float> has it (0x140C23078), with a CDampRad and a CAtanRadNoSec: it goes the shorter way round.
 */
template <typename T, bool IsAngle = false>
class lerp_parameter
{
public:
    lerp_parameter(void) = default;

    /** @param Epsilon this near it has arrived. */
    lerp_parameter(const T& Value, float Rate, float Least, float Epsilon) noexcept : m_LastRate(Rate), m_Epsilon(Epsilon)
    {
        m_Damp.m_Value = Value;
        m_Damp.m_Goal = Value;
        m_Damp.m_Rate = Rate;
        m_Damp.m_MinStep = Least;
        m_Previous = Value;
    }

    /** @brief 0x140125C10 and 0x140349F50 (read). At once if the option has no time, or a rate that is none. */
    void Start(const T& From, const T& To, const LerpOption& Option) noexcept
    {
        m_bIsTimed = false;
        m_bIsHandedOver = false;
        m_Option = Option;

        if (!Option.TakesTime())
        {
            m_Damp.m_Value = To;
            m_Damp.m_Goal = To;

            return;
        }

        SetRate(Option.m_Rate);
        m_Damp.m_MinStep = Option.m_Least >= 0.0f ? Option.m_Least : m_Damp.m_MinStep;
        m_Damp.m_MaxStep = Option.m_Most >= 0.0f ? Option.m_Most : m_Damp.m_MaxStep;
        m_Damp.m_Value = From;
        m_Previous = From;

        if (Option.m_bByRate)
        {
            m_Damp.m_Goal = To;
        }
        else
        {
            static constexpr float kSharpestBend = 16.0f;
            static constexpr float kSlightestBend = 0.01f;

            m_bIsTimed = true;
            m_Atan = { From, From, To, 0.0f, Option.m_Seconds, std::clamp(Option.m_Curve * kSharpestBend, kSlightestBend, kSharpestBend) };
        }
    }

    /** @brief 0x14015CB00 and 0x14064AE50 (read). */
    void Update(float Seconds) noexcept
    {
        static constexpr float kSixtieths = 60.0f; // in a second

        m_Previous = m_Damp.m_Value;

        if (!m_bIsTimed)
        {
            m_Damp.Step(Seconds * kSixtieths);

            if (!IsAway())
            {
                Set(m_Damp.m_Goal);
            }

            return;
        }

        m_Atan.Step(Seconds);
        m_Damp.m_Value = m_Atan.m_Value;
        m_Damp.m_Goal = m_Atan.m_Value;

        if (m_Atan.m_Time >= m_Atan.m_Duration)
        {
            Set(m_Atan.m_Goal);
        }
        else if (m_Option.m_HandOver > 0.0f && m_Atan.m_Time / m_Atan.m_Duration >= m_Option.m_HandOver)
        {
            const T Previous = m_Previous;
            Start(m_Damp.m_Value, m_Atan.m_Goal, LerpOption::ByRate(m_Option.m_Rate));
            m_Previous = Previous;
            m_bIsHandedOver = true;
        }
    }

    /** @brief Slot 1, 0x14015E1C0 (read). A place is always on its way (0x14003EA60). */
    bool IsAway(void) const noexcept
    {
        if constexpr (std::is_same_v<T, float>)
        {
            return std::fabs(GetWay(m_Damp.m_Value, GetTarget())) > m_Epsilon;
        }
        else
        {
            return true;
        }
    }

    bool IsGoing(void) const noexcept { return m_bIsTimed ? m_Atan.m_Duration > m_Atan.m_Time : IsAway(); }

    /** @brief Whether a time has been set for it, and also while the rate brings it home after that. */
    bool IsTimed(void) const noexcept { return m_bIsTimed || m_bIsHandedOver; }

    const T& Get(void) const noexcept { return m_Damp.m_Value; }
    const T& GetTarget(void) const noexcept { return m_bIsTimed ? m_Atan.m_Goal : m_Damp.m_Goal; }

    /** @brief Slot 0, 0x14015D910 (read): how far it has gone in the last step. */
    T GetStep(void) const noexcept { return GetWay(m_Previous, m_Damp.m_Value); }

    /** @brief Arrives there, and stays. */
    void Set(const T& Value) noexcept
    {
        m_bIsTimed = false;
        m_bIsHandedOver = false;
        m_Damp.m_Value = Value;
        m_Damp.m_Goal = Value;
    }

    /** @brief Another target on the way. Of both ways of going: +0x28 and +0x5C. */
    void SetTarget(const T& Target) noexcept
    {
        m_Damp.m_Goal = Target;
        m_Atan.m_Goal = Target;
    }

    void SetValue(const T& Value) noexcept { m_Damp.m_Value = Value; }

    /** @brief A negative rate leaves the last one. */
    void SetRate(float Rate) noexcept
    {
        m_LastRate = Rate >= 0.0f ? Rate : m_LastRate;
        m_Damp.m_Rate = m_LastRate;
    }

private:
    using Damp = std::conditional_t<IsAngle, tp::mot::CDampRad, tp::mot::CDampNo<T, true>>;

    /** @brief For an angle 0x140556A20 and 0x140556A70 (read). */
    static T GetWay(const T& From, const T& To) noexcept
    {
        if constexpr (IsAngle)
        {
            return tp::mot::GetShorterWay(To - From);
        }
        else
        {
            return To - From;
        }
    }

    bool m_bIsTimed = false;                // +0x08
    Damp m_Damp;                            // +0x10
    tp::mot::CAtanNoSec<T, IsAngle> m_Atan; // +0x38
    T m_Previous = {};                      // +0x68
    float m_LastRate = 0.0f;                // +0x8C
    float m_Epsilon = 0.0f;                 // +0x6C
    LerpOption m_Option;                    // +0x70
    bool m_bIsHandedOver = false;           // +0x90
};

using lerp_parameter_rad = lerp_parameter<float, true>;

/**
 * @brief A number of the camera in layers: a layer that is on replaces what is under it, or adds to it, and comes and goes smoothly. The
 * name is ours; retail repeats the code for each (0x140651380 has all of them).
 */
template <typename T, size_t N>
class LayeredValue
{
public:
    enum class Kind : int32_t
    {
        Replaces = 0,
        Adds = 1,
    };

    explicit LayeredValue(const T& Base) noexcept : m_Base(Base) {}

    static constexpr float kUsualEpsilon = 0.001f;

    /** @brief What the layer is when it is not on its way: the first is on from the beginning. Epsilon: so near to its goal it is there. */
    void SetUp(size_t Index, Kind What, const T& Value, bool IsOn = false, float Epsilon = kUsualEpsilon) noexcept
    {
        static constexpr float kRate = 0.1f;
        static constexpr float kLeast = std::is_same_v<T, float> ? 0.001f : 0.0f; // a place comes to its goal without one

        m_Layers[Index] = { Value, IsOn, false, What, { Value, kRate, kLeast, Epsilon } };
    }

    /** @brief The value of the first Count layers over the base. */
    T Get(size_t Count = N) const noexcept
    {
        T Result = m_Base;

        for (size_t Index = 0; Index < Count; ++Index)
        {
            const Layer& Each = m_Layers[Index];

            if (Each.m_bIsOn || Each.m_bEnds)
            {
                Result = Each.m_Kind == Kind::Adds ? Result + Each.m_Lerp.Get() : Each.m_Lerp.Get();
            }
        }

        return Result;
    }

    /** @brief Whether a layer adds or replaces; what is seen of one that is on stays. In 0x140566010 and 0x1405666A0 (read). */
    void SetKind(size_t Index, Kind What) noexcept
    {
        Layer& Each = m_Layers[Index];

        if (Each.m_Kind == What)
        {
            return;
        }

        if (Each.m_bIsOn || Each.m_bEnds)
        {
            Each.m_Lerp.Set(What == Kind::Adds ? Each.m_Lerp.Get() - Get(Index) : Each.m_Lerp.Get() + Get(Index));
        }

        Each.m_Kind = What;
    }

    const T& GetLayer(size_t Index) const noexcept { return m_Layers[Index].m_Lerp.Get(); }
    bool IsOn(size_t Index) const noexcept { return m_Layers[Index].m_bIsOn; }
    lerp_parameter<T>& GetLerp(size_t Index) noexcept { return m_Layers[Index].m_Lerp; }

    void Start(size_t Index, const T& Target, const LerpOption& Option) noexcept
    {
        Layer& Each = m_Layers[Index];
        const T From = Each.m_bIsOn || Each.m_bEnds ? Each.m_Lerp.Get() : GetUnder(Index);
        Each.m_bIsOn = true;
        Each.m_bEnds = false;
        Each.m_Lerp.Start(From, Target, Option);
    }

    /** @brief The layer goes, back to what is under it. 0x140655AD0, 0x140655BD0, 0x140655CD0 and 0x140655DD0 (read in one of them). */
    void End(size_t Index, const LerpOption& Option) noexcept
    {
        Layer& Each = m_Layers[Index];
        Each.m_bIsOn = false;

        if (Each.m_bEnds)
        {
            return;
        }

        if (!Option.TakesTime())
        {
            Each.m_Lerp.Set(Each.m_Value);

            return;
        }

        Each.m_bEnds = true;
        Each.m_Lerp.Start(Each.m_Lerp.Get(), GetUnder(Index), Option);
    }

    /** @brief Every layer is where it was going to. In 0x140651380 (read). */
    void Settle(void) noexcept
    {
        for (Layer& Each : m_Layers)
        {
            if (Each.m_bIsOn || Each.m_bEnds)
            {
                Each.m_bEnds = false;
                Each.m_Lerp.Set(Each.m_Lerp.GetTarget());
            }
        }
    }

    /** @brief 0x140649D50, 0x14064A190 and 0x14064A5D0 (read in one of them). */
    void Update(float Seconds) noexcept
    {
        for (size_t Index = 0; Index < N; ++Index)
        {
            Layer& Each = m_Layers[Index];

            if (Each.m_bEnds && Each.m_Kind == Kind::Replaces)
            {
                Each.m_Lerp.SetTarget(Get(Index));
            }

            if (Each.m_bIsOn || Each.m_bEnds)
            {
                Each.m_Lerp.Update(Seconds);
                Each.m_bEnds = Each.m_bEnds && Each.m_Lerp.IsGoing();
            }
        }
    }

private:
    struct Layer
    {
        T m_Value = {}; // when it is off
        bool m_bIsOn = false;
        bool m_bEnds = false;
        Kind m_Kind = Kind::Adds;
        lerp_parameter<T> m_Lerp;
    };

    T GetUnder(size_t Index) const noexcept { return m_Layers[Index].m_Kind == Kind::Replaces ? Get(Index) : m_Layers[Index].m_Value; }

    T m_Base;
    std::array<Layer, N> m_Layers;
};
