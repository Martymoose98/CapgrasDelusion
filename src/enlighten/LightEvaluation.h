#pragma once

#include <cstdint>

#include "enlighten/LightList.h"
#include "enlighten/Vec128.h"

namespace Enlighten
{

/** @brief Four samples of a cluster. */
struct SampleFour
{
    Points4 m_Positions;
    Points4 m_Normals;
    uint32_t m_Cluster;
    uint32_t m_Index; // of the four among all of the system
};

/**
 * @brief The light that falls on four samples, as the mean of them, added to Sum. A sample gets the light's colour, times the cosine to
 * its normal, times how far the light has faded, times its shadow. 0x140788800, 0x140785D60, 0x140785B70, 0x140785960 and 0x140788D20
 * (read).
 */
Float4 AddBoxSpotlights(const LightList& Lights, const SampleFour& Samples, Float4 Sum) noexcept;
Float4 AddRectangleLights(const LightList& Lights, const SampleFour& Samples, Float4 Sum) noexcept;
Float4 AddDirectionalLights(const LightList& Lights, const SampleFour& Samples, Float4 Sum) noexcept;
Float4 AddPointLights(const LightList& Lights, const SampleFour& Samples, Float4 Sum) noexcept;
Float4 AddSpotlights(const LightList& Lights, const SampleFour& Samples, Float4 Sum) noexcept;

} // namespace Enlighten
