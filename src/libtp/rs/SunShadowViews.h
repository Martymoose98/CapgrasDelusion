#pragma once

#include <array>
#include <cstdint>

#include "libtp/rhi/Device.h"
#include "libtp/rs/ShadowCascades.h"

namespace tp::rs
{

/** @brief What a shader needs to look into the sun's shadow maps. Ours: retail's passes ask PassShadow for each of them. */
struct SunShadowViews
{
    rhi::RefPtr<rhi::ConstantBufferView> m_Constants; // CbShadow; missing without a sun
    std::array<rhi::RefPtr<rhi::TextureView>, kMaxCascades> m_Maps;
    uint32_t m_CascadeCount = 0;
};

} // namespace tp::rs
