#pragma once

#include <cstdint>

#include "enlighten/DirectInputLighting.h"
#include "enlighten/IrradianceSolver.h"
#include "enlighten/MaterialBuffers.h"
#include "enlighten/RadDataBlock.h"

namespace Enlighten
{

/** @brief A solved lightmap on its way back to the clusters. */
struct ResampleBounceParameters
{
    const ResamplingHeader* m_ResamplingData;
    const HalfColour* m_Irradiance; // the lightmap
    int32_t m_IrradiancePitch;      // in pixels
    SolverHistory m_History;        // of the solver: it says which groups are new
    float m_IrradianceScale;        // that the solver multiplied by, and that is taken out again; 0 for none
    IncidentLightingBuffer* m_BounceLighting;
};

/**
 * @brief Gives each cluster the light of its pixel, as input for the next solve. Only for groups that were solved since the last call: so
 * the light goes on from surface to surface, one step with every solve, until nothing changes any more. 0x1407603E0 with 0x14073D340 and
 * 0x14075E8D0 (read); the name is retail's (an error text).
 *
 * Retail has nine more of these: for four other formats, and for all five a slower kind that mixes several pixels. The setting that asks
 * for the slower ones is 0 in the game (0x140715D00, read).
 * @return false when a part is missing or of another size.
 */
bool DoResampleBounce(const ResampleBounceParameters& Parameters) noexcept;

} // namespace Enlighten
