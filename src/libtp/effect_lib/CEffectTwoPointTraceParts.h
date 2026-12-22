#pragma once

#include <vector>

#include "libtp/effect_lib/CEffectPartsBase.h"
#include "libtp/effect_lib/CRingBuff.h"
#include "libtp/effect_lib/EffectDrawList.h"

namespace tp::effect_lib
{

/**
 * @brief A stripe between two points that the game gives anew in every frame: the two ends of a blade, or two that a band holds together.
 * Class name from RTTI, for the kind 4. The particle gives only its colour, its texture and its life; where it flies does not matter.
 */
class CEffectTwoPointTraceParts final : public CEffectPartsBase
{
public:
    CEffectTwoPointTraceParts(CEffect& Effect, CEffectMan& Manager, const eft::ResEfd& File, const eft::EmitterRecord& Emitter,
                              const eft::ParticleRecord& Particle, uint32_t Capacity);

    /** @brief 0x140830420 (read). */
    void SetTracePoints(const TracePoints& Points) override;

    /** @brief 0x1408308C0 (read). */
    void SetTraceColors(const Vector4& First, const Vector4& Second) override;

private:
    /** @brief The two edges of a particle's stripe. */
    struct Trace
    {
        CRingBuff m_First;  // +0x180
        CRingBuff m_Second; // +0x3B0
    };

    /** @brief 0x1407FE500 (read): the stripe has no points until the game gives some. */
    void OnBorn(CParticleStatus& Particle) override;

    /** @brief 0x14080BE20 (read), in its parts. */
    void DrawParticles(const Vector4& EffectColor, const EffectRunKind& Kind, EffectDrawList& List) override;
    void DrawStripe(const CParticleStatus& Particle, const Vector4& Color, const EffectRunKind& Kind, EffectDrawList& List) const;

    uint32_t m_PointCount;                              // +0x830 in one with 32 points
    Vector4 m_FirstColor = { 1.0f, 1.0f, 1.0f, 1.0f };  // +0x840
    Vector4 m_SecondColor = { 1.0f, 1.0f, 1.0f, 1.0f }; // +0x850
    std::vector<Trace> m_Traces;
};

} // namespace tp::effect_lib
