#include "libtp/effect_lib/CEffectCrossParts.h"

#include "libtp/effect_lib/EffectDrawList.h"

namespace tp::effect_lib
{

void CEffectCrossParts::DrawParticles(const Vector4& EffectColor, const EffectRunKind& Kind, EffectDrawList& List)
{
    ForEach(
        [&](const CParticleStatus& Particle)
        {
            const CurvePlace Place = Particle.GetCurvePlace();
            const CMatrix World = GetParticleWorld(Particle);
            const Vector4 Scale = GetSpriteScale(Place);
            const float Width = Scale.m_X * Particle.m_Size[0];
            const float Height = Scale.m_Y * Particle.m_Size[1];

            Vector4 Color = GetParticleColor(Particle, Place) * EffectColor;
            Color.m_W *= GetFacingOpacity(World);

            EffectRunKind Own = Kind;
            Own.m_Textures = GetTextures(Particle);

            const Vector4 Sides[] = { { Width, 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, Width, 0.0f } };
            const Vector4 Up = { 0.0f, Height, 0.0f, 0.0f };

            for (const Vector4& Side : Sides)
            {
                Quad Shown;
                Shown.m_Places[0] = TransformPoint(World, (Side + Up) * -1.0f);
                Shown.m_Places[1] = TransformPoint(World, Up - Side);
                Shown.m_Places[2] = TransformPoint(World, Side - Up);
                Shown.m_Places[3] = TransformPoint(World, Side + Up);
                Shown.m_ColorBelow = Color;
                Shown.m_ColorAbove = Color;
                Shown.m_Area = GetTexturePlace(Particle).m_Now;
                AddQuad(Shown, Own, List);
            }
        });
}

} // namespace tp::effect_lib
