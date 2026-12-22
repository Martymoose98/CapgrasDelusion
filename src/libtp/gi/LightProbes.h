#pragma once

#include <array>

#include "libtp/rhi/Resources.h"

namespace tp::gi
{

/**
 * @brief The light of the probes, for everything without a lightmap: what GiManager gives to the passes (0x140712DD0, read). The materials
 * find the block of a pixel in m_Indirection and take the light from the same place of three volumes. The struct is ours.
 */
struct LightProbes
{
    rhi::RefPtr<rhi::ConstantBufferView> m_Constants; // rs::SystemCbLightProbe
    rhi::RefPtr<rhi::TextureView> m_Indirection;
    std::array<rhi::RefPtr<rhi::TextureView>, 3> m_Coefficients; // red, green, blue
};

} // namespace tp::gi
