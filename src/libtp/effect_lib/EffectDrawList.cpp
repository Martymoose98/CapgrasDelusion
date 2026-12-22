#include "libtp/effect_lib/EffectDrawList.h"

#include <iterator>

namespace tp::effect_lib
{

void EffectDrawList::Clear(void) noexcept
{
    m_Vertices.clear();
    m_Runs.clear();
}

void EffectDrawList::Add(const EffectRunKind& Kind, const EffectVertex (&Corners)[kCornerCount])
{
    if (m_Runs.empty() || m_Runs.back().m_Kind != Kind)
    {
        m_Runs.push_back({ Kind, static_cast<uint32_t>(m_Vertices.size() / kCornerCount), 0 });
    }

    ++m_Runs.back().m_QuadCount;
    m_Vertices.insert(m_Vertices.end(), std::begin(Corners), std::end(Corners));
}

void EffectDrawLists::Clear(void) noexcept
{
    m_Lights.clear();
    m_Models.clear();
    m_DepthOnly.Clear();
    m_Solid.Clear();
    m_Blended.Clear();
    m_Distortion.Clear();
    m_GBuffer.Clear();
}

EffectDrawList& EffectDrawLists::Choose(const EffectRunKind& Kind) noexcept
{
    if (Kind.m_Blend == eft::ParticleRecord::Blend_Add6)
    {
        return m_Blended;
    }

    if (Kind.m_Shader == static_cast<uint32_t>(EffectShader::Distortion))
    {
        return m_Distortion;
    }

    if (IsSolidShader(Kind.m_Shader))
    {
        return m_GBuffer;
    }

    switch (Kind.m_Blend)
    {
    case eft::ParticleRecord::Blend_DepthOnly:
        return m_DepthOnly;
    case eft::ParticleRecord::Blend_None:
        return m_Solid;
    default:
        return m_Blended;
    }
}

} // namespace tp::effect_lib
