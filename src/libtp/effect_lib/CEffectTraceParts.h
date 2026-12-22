#pragma once

#include <cstdint>
#include <vector>

#include "libtp/effect_lib/CEffectPartsBase.h"
#include "libtp/effect_lib/EffectDrawList.h"

namespace tp::effect_lib
{

/** @brief The last few points of something; the oldest falls out. Class name from RTTI, where it is a template of type and length. */
class CRingBuff
{
public:
    /** @brief Empties it. @param Capacity at least 1. */
    void Reset(uint32_t Capacity);
    void Add(const Vector4& Value) noexcept;

    /** @brief In the place of the newest one. */
    void ReplaceNewest(const Vector4& Value) noexcept;

    uint32_t GetCount(void) const noexcept { return m_Count; }

    /** @brief @param Number 0 for the oldest. */
    const Vector4& Get(uint32_t Number) const noexcept;
    const Vector4& GetNewest(void) const noexcept { return Get(m_Count - 1); }

private:
    std::vector<Vector4> m_Values;
    uint32_t m_Next = 0;
    uint32_t m_Count = 0;
};

/**
 * @brief Stripes that particles draw behind themselves: the trail of a blade, a thread of smoke. Class name from RTTI, for the kinds 2 and
 * 5. A particle flies like a sprite, and leaves a point every few frames; between the points the stripe is a row of quads.
 */
class CEffectTraceParts final : public CEffectPartsBase
{
public:
    CEffectTraceParts(CEffect& Effect, CEffectMan& Manager, const eft::ResEfd& File, const eft::EmitterRecord& Emitter,
                      const eft::ParticleRecord& Particle, uint32_t Capacity);

private:
    /** @brief What CTraceParticle has on top of CParticleStatus. */
    struct Trace
    {
        int32_t m_FrameCount = 0; // +0x170, goes on from one life to the next
        CRingBuff m_Points;       // +0x180
        CRingBuff m_Sides;        // across the stripe, for those that do not turn to the camera
    };

    /** @brief The two ends of a cut through the stripe. */
    struct Cut
    {
        Vector4 m_Left;
        Vector4 m_Right;
    };

    /** @brief What does not change along a stripe. */
    struct Stripe
    {
        const Trace& m_Trace;
        uint16_t m_Random;
        float m_Width;      // from its middle
        Vector4 m_ToCamera; // the camera's z axis
    };

    /** @brief 0x1407FDF50 (read). */
    void OnBorn(CParticleStatus& Particle) override;

    /** @brief 0x140825370 (read). */
    void OnMoved(CParticleStatus& Particle, float Seconds) override;

    /** @brief 0x1408085F0 (read), in its parts. */
    void DrawParticles(const Vector4& EffectColor, const EffectRunKind& Kind, EffectDrawList& List) override;
    void DrawStripe(const CParticleStatus& Particle, const Vector4& Color, const EffectRunKind& Kind, EffectDrawList& List) const;

    /** @brief The place of a particle and the axis across its stripe. */
    void GetPoint(const CParticleStatus& Particle, Vector4& Place, Vector4& Side) const noexcept;

    /** @brief Leaves a point, with some more on a curve from the last one to it. */
    static void AddSmoothly(Trace& Target, const Vector4& Place, const Vector4& Side, uint32_t Steps);

    /** @brief A point as it is drawn: with the effect, and moved by the wobbling. @param Number 0 for the oldest. */
    Vector4 GetDrawnPoint(const Stripe& Source, uint32_t Number) const noexcept;

    /** @brief How far the wobbling moves a point, more towards the stripe's end. 0x1407F9000 (read). @param FromEnd 0 for the newest. */
    Vector4 GetWobble(uint16_t Random, uint32_t FromEnd) const noexcept;

    /** @brief From the middle to the side of a cut. False if the stripe is seen from its end there. */
    bool GetHalfCut(const Stripe& Source, uint32_t Number, const Vector4& Way, Vector4& Half) const noexcept;

    /** @brief Where the quad that ends at a point has its texture, top and bottom. */
    void SetTexture(TextureArea& Area, const TextureArea& Whole, uint32_t Number, uint32_t Count, bool bFirst) const noexcept;

    uint32_t m_PointCount;     // +0xE630 in one with 16 particles
    float m_WobbleTime = 0.0f; // +0xE634, runs faster with more particles
    std::vector<Trace> m_Traces;
};

} // namespace tp::effect_lib
