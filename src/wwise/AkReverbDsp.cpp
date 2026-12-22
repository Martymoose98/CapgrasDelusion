#include "wwise/AkReverbDsp.h"

#include <algorithm>
#include <cmath>

float AkGetReverbGain(float Decibels) noexcept
{
    static constexpr float kDecadesPerDecibel = 0.05f;

    return std::pow(10.0f, Decibels * kDecadesPerDecibel);
}

uint32_t AkGetPrimeLength(uint32_t Length, uint32_t Previous) noexcept
{
    Length |= 1;
    const auto Root = static_cast<uint32_t>(std::sqrt(static_cast<double>(Length)));

    const auto HasDivisor = [Root](uint32_t Number)
    {
        for (uint32_t Divisor = 3; Divisor <= Root; Divisor += 2)
        {
            if (Number % Divisor == 0)
            {
                return true;
            }
        }

        return false;
    };

    while (HasDivisor(Length) || Length == Previous)
    {
        Length += 2;
    }

    return Length;
}

float AkReverbRandom::Spread(float Value, float Percent) noexcept
{
    static constexpr uint32_t kFactor = 196314165;
    static constexpr uint32_t kSummand = 907633515;
    static constexpr float kSharePerPercent = 0.01f / 4294967296.0f; // of the generator's 2^32 numbers

    m_State = m_State * kFactor + kSummand;

    return Percent * kSharePerPercent * Value * static_cast<float>(m_State) + Value;
}

void AkReverbDelay::Reset(size_t Length)
{
    m_Samples.assign(Length, 0.0f);
    m_Position = 0;
}

void AkReverbDelay::Process(std::span<float> Samples) noexcept
{
    while (!Samples.empty() && !m_Samples.empty())
    {
        const size_t Count = std::min(Samples.size(), m_Samples.size() - m_Position);
        std::swap_ranges(Samples.begin(), Samples.begin() + Count, m_Samples.begin() + m_Position);
        Samples = Samples.subspan(Count);
        m_Position = (m_Position + Count) % m_Samples.size();
    }
}
