#include "libtp/effect_lib/CEffectTwoPointTraceParts.h"

#include <algorithm>

#include "libtp/eft/ResEfd.h"

namespace tp::effect_lib
{

using eft::ParticleRecord;

/** @brief In 0x1407F9A30 (read): twice the points that the particle asks for. */
static uint32_t GetPointCount(const ParticleRecord& Particle) noexcept
{
    static constexpr float kRounding = 0.01f;
    static constexpr int32_t kDefault = 128;
    static constexpr int32_t kLeast = 4;
    static constexpr int32_t kMost = 256;

    const int32_t Wanted = 2 * static_cast<int32_t>(Particle.m_StripePoints + kRounding);

    return static_cast<uint32_t>(Wanted <= 1 ? kDefault : std::clamp(Wanted, kLeast, kMost));
}

CEffectTwoPointTraceParts::CEffectTwoPointTraceParts(CEffect& Effect, CEffectMan& Manager, const eft::ResEfd& File,
                                                     const eft::EmitterRecord& Emitter, const ParticleRecord& Particle, uint32_t Capacity)
    : CEffectPartsBase(Effect, Manager, File, Emitter, Particle, Capacity), m_PointCount(GetPointCount(Particle)), m_Traces(Capacity)
{
}

void CEffectTwoPointTraceParts::OnBorn(CParticleStatus& Particle)
{
    Trace& Target = m_Traces[GetIndex(Particle)];
    Target.m_First.Reset(m_PointCount);
    Target.m_Second.Reset(m_PointCount);
}

void CEffectTwoPointTraceParts::SetTracePoints(const TracePoints& Points)
{
    int32_t Number = 0;

    ForEach(
        [&](const CParticleStatus& Particle)
        {
            if (Number++ != Points.m_Particle)
            {
                return;
            }

            Trace& Target = m_Traces[GetIndex(Particle)];

            if (Points.m_Back < 0)
            {
                Target.m_First.Add(Points.m_First);
                Target.m_Second.Add(Points.m_Second);
            }
            else if (static_cast<uint32_t>(Points.m_Back) < Target.m_First.GetCount())
            {
                Target.m_First.Replace(static_cast<uint32_t>(Points.m_Back), Points.m_First);
                Target.m_Second.Replace(static_cast<uint32_t>(Points.m_Back), Points.m_Second);
            }
        });
}

void CEffectTwoPointTraceParts::SetTraceColors(const Vector4& First, const Vector4& Second)
{
    m_FirstColor = First;
    m_SecondColor = Second;
}

void CEffectTwoPointTraceParts::DrawStripe(const CParticleStatus& Particle, const Vector4& Color, const EffectRunKind& Kind,
                                           EffectDrawList& List) const
{
    const Trace& Source = m_Traces[GetIndex(Particle)];
    const uint32_t Count = Source.m_First.GetCount();

    if (Count < 2)
    {
        return;
    }

    const eft::CurveRecord* const OpacityCurve = GetCurve(m_Particle.m_StripeOpacityCurve);
    const TextureArea Whole = GetTexturePlace(Particle).m_Now;
    const float Quads = static_cast<float>(Count - 1);
    const float Height = (Whole.m_Bottom - Whole.m_Top) / Quads;
    TextureArea Area = Whole;
    Vector4 ColorBefore = Color;

    for (uint32_t Number = 1; Number < Count; ++Number)
    {
        Vector4 ColorNow = Color;

        if (OpacityCurve != nullptr)
        {
            const CurvePlace Place = CurvePlace::Make(static_cast<float>(Count - 1 - Number) * (CurvePlace::kLastSample / Quads));
            ColorNow.m_W = Evaluate(*OpacityCurve, Place) * Color.m_W;
            ColorBefore.m_W = Number == 1 ? ColorNow.m_W : ColorBefore.m_W;
        }

        // The texture begins at the oldest point and goes on upwards, out of its area.
        Area.m_Top = Whole.m_Top - static_cast<float>(Number) * Height;
        Area.m_Bottom = Whole.m_Top - static_cast<float>(Number - 1) * Height;

        AddQuad({ { Source.m_Second.Get(Number - 1), Source.m_Second.Get(Number), Source.m_First.Get(Number - 1),
                    Source.m_First.Get(Number) },
                  { ColorBefore * m_SecondColor, ColorNow * m_SecondColor, ColorBefore * m_FirstColor, ColorNow * m_FirstColor },
                  Area },
                Kind, List);

        ColorBefore = ColorNow;
    }
}

void CEffectTwoPointTraceParts::DrawParticles(const Vector4& EffectColor, const EffectRunKind& Kind, EffectDrawList& List)
{
    ForEach(
        [&](const CParticleStatus& Particle)
        {
            EffectRunKind Own = Kind;
            Own.m_Textures = GetTextures(Particle);
            DrawStripe(Particle, GetParticleColor(Particle, Particle.GetCurvePlace()) * EffectColor, Own, List);
        });
}

} // namespace tp::effect_lib
