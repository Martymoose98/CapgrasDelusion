#include <cmath>
#include <numbers>

#include "wwise/AkVorbisDecoder.h"

/**
 * The transform is a DCT-IV of half the block, unfolded; the DCT-IV is a complex Fourier transform of a quarter of the block with a
 * twist before and after it. With M = N/2 and z[k] = (X[2k] + i X[M-1-2k]) t[k], t[k] = exp(-i pi (8k+1) / 8M):
 * w = FFT(z) t, Y[2n] = Re w[n], Y[M-1-2n] = -Im w[n].
 */
AkVorbisMdct::AkVorbisMdct(uint32_t BlockSize) : m_BlockSize(BlockSize)
{
    const uint32_t Half = BlockSize / 2;
    const uint32_t Quarter = BlockSize / 4;

    m_Twist.resize(Quarter);
    m_Roots.resize(Quarter / 2);
    m_Order.resize(Quarter);
    m_Work.resize(Quarter);
    m_Cosine.resize(Half);

    for (uint32_t Index = 0; Index < Quarter; ++Index)
    {
        const double Angle = -std::numbers::pi * (8.0 * Index + 1.0) / (8.0 * Half);
        m_Twist[Index] = { static_cast<float>(std::cos(Angle)), static_cast<float>(std::sin(Angle)) };
    }

    for (uint32_t Index = 0; Index < Quarter / 2; ++Index)
    {
        const double Angle = -2.0 * std::numbers::pi * Index / Quarter;
        m_Roots[Index] = { static_cast<float>(std::cos(Angle)), static_cast<float>(std::sin(Angle)) };
    }

    for (uint32_t Index = 0, Reversed = 0; Index < Quarter; ++Index)
    {
        m_Order[Index] = Reversed;
        uint32_t Bit = Quarter / 2;

        for (; Bit != 0 && (Reversed & Bit) != 0; Bit /= 2)
        {
            Reversed ^= Bit;
        }

        Reversed |= Bit;
    }
}

/** @brief A radix-2 Fourier transform of m_Work, whose elements are in bit-reversed order already. */
void AkVorbisMdct::Transform(void)
{
    const uint32_t Count = static_cast<uint32_t>(m_Work.size());

    for (uint32_t Size = 2; Size <= Count; Size *= 2)
    {
        const uint32_t Stride = Count / Size;

        for (uint32_t Start = 0; Start < Count; Start += Size)
        {
            for (uint32_t Index = 0; Index < Size / 2; ++Index)
            {
                const Complex Root = m_Roots[size_t{ Index } * Stride];
                Complex& Even = m_Work[Start + Index];
                Complex& Odd = m_Work[Start + Index + Size / 2];
                const Complex Turned = { Odd.m_Real * Root.m_Real - Odd.m_Imaginary * Root.m_Imaginary,
                                         Odd.m_Real * Root.m_Imaginary + Odd.m_Imaginary * Root.m_Real };

                Odd = { Even.m_Real - Turned.m_Real, Even.m_Imaginary - Turned.m_Imaginary };
                Even = { Even.m_Real + Turned.m_Real, Even.m_Imaginary + Turned.m_Imaginary };
            }
        }
    }
}

void AkVorbisMdct::Inverse(const float* Input, float* Output)
{
    const uint32_t Half = m_BlockSize / 2;
    const uint32_t Quarter = m_BlockSize / 4;

    for (uint32_t Index = 0; Index < Quarter; ++Index)
    {
        const float Real = Input[2 * Index];
        const float Imaginary = Input[Half - 1 - 2 * Index];
        const Complex& Twist = m_Twist[Index];

        m_Work[m_Order[Index]] = { Real * Twist.m_Real - Imaginary * Twist.m_Imaginary,
                                   Real * Twist.m_Imaginary + Imaginary * Twist.m_Real };
    }

    Transform();

    for (uint32_t Index = 0; Index < Quarter; ++Index)
    {
        const Complex& Value = m_Work[Index];
        const Complex& Twist = m_Twist[Index];

        m_Cosine[2 * Index] = Value.m_Real * Twist.m_Real - Value.m_Imaginary * Twist.m_Imaginary;
        m_Cosine[Half - 1 - 2 * Index] = -(Value.m_Real * Twist.m_Imaginary + Value.m_Imaginary * Twist.m_Real);
    }

    // The DCT-IV goes on beyond its end as its own negated mirror; the block is the stretch from the middle on.
    for (uint32_t Index = 0; Index < Quarter; ++Index)
    {
        Output[Index] = m_Cosine[Quarter + Index];
        Output[Quarter + Index] = -m_Cosine[Half - 1 - Index];
        Output[Half + Index] = -m_Cosine[Quarter - 1 - Index];
        Output[Half + Quarter + Index] = -m_Cosine[Index];
    }
}
