#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "enlighten/GeoGuid.h"
#include "enlighten/IndirectInputLighting.h"
#include "enlighten/Vec128.h"

// What the solvers of lightmaps and probes have in common. Only for them.

namespace Enlighten
{

inline constexpr size_t kClustersAtOnce = 16;

/** @brief Turns the stored scale of a cluster, times the square of a stored root, into a weight from 0 to 1. 0x140CCA8BC (read). */
inline constexpr float kClusterWeightScale = 1.0f / (15.0f * 15.0f * 65535.0f);

/** @brief Denormal numbers count as 0 while this lives, as in retail's solvers (0x140762B40, read). */
class DenormalsAreZero
{
public:
    DenormalsAreZero(void) noexcept : m_Before(_mm_getcsr())
    {
        static constexpr uint32_t kFlushResults = 0x8000;
        static constexpr uint32_t kFlushOperands = 0x0040;

        _mm_setcsr(m_Before | kFlushResults | kFlushOperands);
    }

    ~DenormalsAreZero(void) { _mm_setcsr(m_Before); }

    DenormalsAreZero(const DenormalsAreZero&) = delete;
    DenormalsAreZero& operator=(const DenormalsAreZero&) = delete;

private:
    uint32_t m_Before;
};

inline constexpr size_t kSolverDirectionCount = 256;

/** @brief The directions that a byte can stand for: none at all, and 255 points spread evenly over the unit sphere. */
std::span<const Float4, kSolverDirectionCount> GetSolverDirections(void) noexcept;

/**
 * @brief The weights are unpacked in four parts of four clusters: 0 2 4 6, 1 3 5 7, 8 10 12 14, 9 11 13 15.
 * @return the first cluster of a part; the other three are every second one from there.
 */
constexpr size_t GetFirstOfPart(size_t Part) noexcept
{
    return Part / 2 * (kClustersAtOnce / 2) + Part % 2;
}

/** @brief The weights of sixteen clusters, from the eight bytes that hold their roots. */
struct UnpackedWeights
{
    Float4 m_Parts[4]; // see GetFirstOfPart

    explicit UnpackedWeights(const uint8_t* Packed) noexcept
    {
        static constexpr int kBitsPerRoot = 4;
        static constexpr int16_t kRootMask = 0x0F;
        const __m128i Zero = _mm_setzero_si128();
        const __m128i Bytes = _mm_unpacklo_epi8(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(Packed)), Zero);
        const __m128i EvenRoots = _mm_and_si128(Bytes, _mm_set1_epi16(kRootMask));
        const __m128i OddRoots = _mm_srli_epi16(Bytes, kBitsPerRoot);
        const __m128i Even = _mm_mullo_epi16(EvenRoots, EvenRoots);
        const __m128i Odd = _mm_mullo_epi16(OddRoots, OddRoots);

        m_Parts[0] = _mm_cvtepi32_ps(_mm_unpacklo_epi16(Even, Zero));
        m_Parts[1] = _mm_cvtepi32_ps(_mm_unpacklo_epi16(Odd, Zero));
        m_Parts[2] = _mm_cvtepi32_ps(_mm_unpackhi_epi16(Even, Zero));
        m_Parts[3] = _mm_cvtepi32_ps(_mm_unpackhi_epi16(Odd, Zero));
    }
};

/** @brief The mean of red, green and blue. */
inline float GetMeanColour(Float4 Light) noexcept
{
    static constexpr float kThird = 1.0f / 3.0f;

    return Dot4(KeepXyz(Float4::Splat(kThird)), Light).GetX();
}

/**
 * @brief Pairs the systems that the data names with their light. A system that is not loaded, or whose light has another size, is black.
 * 0x14075E820 with 0x140762FD0 (read). So is the last one of every list, which is no system: it makes the clusters of a group an even
 * number, and has no number of its own for the one it adds. The game never has light for it.
 * @param Systems the ids of the data, and Sizes how many values each has to have, less one.
 * @param Lighting in the same order. @param Sky for the system that is the sky.
 * @return null, or what is wrong.
 */
const char* FindInputs(std::span<const Geo::GeoGuid> Systems, std::span<const int32_t> Sizes,
                       std::span<const InputLightingBuffer* const> Lighting, const InputLightingBuffer* Sky,
                       const InputLightingBuffer** Inputs) noexcept;

/** @brief Whether the stored hash is of these systems; it is brought up to date. 0x14075FF40 with 0x14075FFB0 (read). */
bool UpdateInputHash(std::span<const InputLightingBuffer* const> Inputs, float& StoredHash) noexcept;

} // namespace Enlighten
