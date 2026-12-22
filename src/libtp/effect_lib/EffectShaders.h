#pragma once

#include "libtp/effect_lib/EffectDrawList.h"
#include "libtp/rhi/Device.h"

namespace tp::effect_lib
{

/** @brief What the shaders are told once for a view: cbChangesEveryFrame, by the names in the shaders (read). */
struct EffectFrameConstants
{
    float m_Projection[4][4]; // from the world into the picture
    float m_FogFar;
    float m_FogDistanceRev; // 1 / the way over which the fog comes
    float m_ZAlphaDepth;    // the picture's far distance / that at which a soft particle is whole
    float m_ZAlphaRevStart;
    float m_ZAlphaRevEnd;
    float m_ScreenSize[2]; // the part of the target that is drawn into, 1 for all of it
    float m_ScreenStartOffset[2];
    float m_ZFar;
    float m_DynamicResolutionScale[2];
};

static_assert(offsetof(EffectFrameConstants, m_ZAlphaDepth) == 72);
static_assert(offsetof(EffectFrameConstants, m_ZFar) == 100);
static_assert(sizeof(EffectFrameConstants) == 112);

/** @brief The three stages of a sprite. */
struct EffectProgram
{
    rhi::RefPtr<rhi::Shader> m_Vertex;
    rhi::RefPtr<rhi::Shader> m_Geometry;
    rhi::RefPtr<rhi::Shader> m_Pixel;

    bool IsComplete(void) const noexcept { return m_Vertex && m_Geometry && m_Pixel; }
};

/**
 * @brief Builds one of the sprites' programs. Retail has twenty of them compiled into the executable (table in 0x14081EBF0, read); ours are
 * written anew from those that a level uses. Anything else gives an empty program.
 */
EffectProgram BuildEffectProgram(rhi::Device& Device, EffectShader Shader);

} // namespace tp::effect_lib
