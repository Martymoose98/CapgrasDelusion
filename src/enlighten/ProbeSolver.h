#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "enlighten/IndirectInputLighting.h"
#include "enlighten/RadProbeSetCore.h"
#include "enlighten/Vec128.h"

namespace Enlighten
{

/**
 * @brief The light that comes to a probe from all sides, as spherical harmonics of the first order: for red, green and blue the light as a
 * whole, then how much more of it comes from +x, +y and +z.
 */
struct alignas(16) ProbeLight
{
    static constexpr size_t kColourCount = 3;
    static constexpr size_t kCoefficientCount = 4;

    float m_Coefficients[kColourCount][kCoefficientCount];
};

static_assert(sizeof(ProbeLight) == 48);

/**
 * @brief The 256 directions of the solver, turned into the axes of a probe set and written as spherical harmonics. Sets with the same axes
 * share one; all of the game's have the same. 0x140737A30 (read); retail's has the second order behind it, which the game does not use.
 */
class DirectionPalette
{
public:
    explicit DirectionPalette(const RadProbeSetMetaData& ProbeSet) noexcept;

    /** @brief Whether it is made for the axes of a set. In 0x14073B710 (read). */
    bool IsFor(const RadProbeSetMetaData& ProbeSet) const noexcept;

    Float4 operator[](size_t Direction) const noexcept { return m_Directions[Direction]; }

private:
    float m_Axes[3][4];
    std::array<uint8_t, RadProbeSetMetaData::kMaxCoefficients> m_CoefficientOrder;
    std::array<Float4, 256> m_Directions; // one for every value of a byte
};

/** @brief One probe set to solve. The name is retail's (error texts). */
struct EntireProbeSetTask
{
    const RadProbeSetCore* m_CoreProbeSet;
    std::span<const InputLightingBuffer* const> m_InputLighting; // for each system of the header; null where it is not loaded
    const InputLightingBuffer* m_Environment;                    // the sky's; null for a black one
    const DirectionPalette* m_DirectionPalette;
    std::span<ProbeLight> m_Output;  // m_NumProbesOutput: the probes, and behind them the virtual ones
    std::span<float> m_History;      // see GetProbeHistoryCount; starts as zeros
    float m_CoherenceThreshold;      // as in IrradianceTask; 0 or below solves all, and leaves the history as it is
    float m_LeastLight;              // as in IrradianceTask, but as 128ths
};

/** @brief How many floats a set needs to remember how its light has changed: one for each group of probes, and a hash. */
size_t GetProbeHistoryCount(const RadProbeSetCore& ProbeSet) noexcept;

/** @brief The memory SolveEntireProbeSet needs. */
size_t GetProbeScratchSize(const RadProbeSetCore& ProbeSet) noexcept;

/**
 * @brief Works out the light of all probes of a set, and the virtual ones, which are the mean of two others each. 0x14073B710 with
 * 0x1407337B0, 0x140731810 and 0x140731590 (read).
 *
 * Retail can also solve a part of the octree's levels (0x140731B10), give out bytes instead of floats, and the second order; the game asks
 * for none of it.
 * @param SolvedProbes how many were worked out anew, without the virtual ones.
 * @return null, or what is wrong with the task.
 */
const char* SolveEntireProbeSet(const EntireProbeSetTask& Task, std::span<uint8_t> Scratch, uint32_t& SolvedProbes) noexcept;

} // namespace Enlighten
