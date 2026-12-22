#include "libtp/effect_lib/CEffectTraceParts.h"

#include <algorithm>
#include <cmath>

#include "libtp/effect_lib/CEffect.h"
#include "libtp/effect_lib/CEffectMan.h"
#include "libtp/eft/ResEfd.h"

namespace tp::effect_lib
{

using eft::ParticleRecord;

void CRingBuff::Reset(uint32_t Capacity)
{
    m_Values.assign(Capacity, {});
    m_Next = 0;
    m_Count = 0;
}

void CRingBuff::Add(const Vector4& Value) noexcept
{
    const auto Capacity = static_cast<uint32_t>(m_Values.size());

    m_Values[m_Next] = Value;
    m_Next = (m_Next + 1) % Capacity;
    m_Count = std::min(m_Count + 1, Capacity);
}

void CRingBuff::ReplaceNewest(const Vector4& Value) noexcept
{
    m_Values[m_Next != 0 ? m_Next - 1 : m_Values.size() - 1] = Value;
}

const Vector4& CRingBuff::Get(uint32_t Number) const noexcept
{
    return m_Values[(m_Next + m_Values.size() - m_Count + Number) % m_Values.size()];
}

static uint32_t GetPointCount(const ParticleRecord& Particle, uint32_t Capacity) noexcept
{
    static constexpr uint32_t kMostOfOne = 256; // an emitter with a single particle has room for more
    static constexpr uint32_t kMost = 98;
    static constexpr float kRounding = 0.5f;

    const uint32_t Most = Capacity == 1 ? kMostOfOne : kMost;
    const auto Wanted = static_cast<int32_t>(Particle.m_StripePoints + kRounding);

    return Wanted > 0 ? std::min(static_cast<uint32_t>(Wanted), Most) : Most;
}

CEffectTraceParts::CEffectTraceParts(CEffect& Effect, CEffectMan& Manager, const eft::ResEfd& File, const eft::EmitterRecord& Emitter,
                                     const ParticleRecord& Particle, uint32_t Capacity)
    : CEffectPartsBase(Effect, Manager, File, Emitter, Particle, Capacity), m_PointCount(GetPointCount(Particle, Capacity)),
      m_Traces(Capacity)
{
}

void CEffectTraceParts::GetPoint(const CParticleStatus& Particle, Vector4& Place, Vector4& Side) const noexcept
{
    static constexpr float kAlongX = 0.6f; // in 0x140825370, for EmitterRecord::m_Rotation.w

    const CMatrix& Emitter = m_Particle.m_bStripeFollows != 0 ? m_Local : m_World;
    const CMatrix World = m_Particle.m_bWorld != 0 ? Particle.m_Transform : Multiply(Emitter, Particle.m_Transform);
    const uint32_t Axis = m_Emitter.m_Rotation.m_W >= kAlongX ? 0 : 1;

    Place = GetTranslation(World);
    Side = { World.m_Rows[0][Axis], World.m_Rows[1][Axis], World.m_Rows[2][Axis], 0.0f };
}

void CEffectTraceParts::OnBorn(CParticleStatus& Particle)
{
    Trace& Target = m_Traces[GetIndex(Particle)];
    Vector4 Place;
    Vector4 Side;
    GetPoint(Particle, Place, Side);

    Target.m_Points.Reset(m_PointCount);
    Target.m_Sides.Reset(m_PointCount);
    Target.m_Points.Add(Place);
    Target.m_Sides.Add(Side);
}

void CEffectTraceParts::AddSmoothly(Trace& Target, const Vector4& Place, const Vector4& Side, uint32_t Steps)
{
    static constexpr float kHalf = 0.5f; // 0x140AD8D50

    const Vector4 Last = Target.m_Points.GetNewest();
    const Vector4 LastSide = Target.m_Sides.GetNewest();
    const Vector4 Way = Place - Last;
    const float Distance = GetLength(Way);

    if (Distance <= 0.0f)
    {
        for (uint32_t Step = 0; Step < Steps; ++Step)
        {
            Target.m_Points.Add(Place);
            Target.m_Sides.Add(Side);
        }

        return;
    }

    // The way into the last point, from the one of the time before.
    const Vector4 WayOut = Normalize(Way) * Distance;
    Vector4 WayIn = WayOut;
    const uint32_t Count = Target.m_Points.GetCount();

    if (Count >= Steps + 1)
    {
        const Vector4 Before = Last - Target.m_Points.Get(Count - 1 - Steps);
        const float Length = GetLength(Before);
        WayIn = Length > 0.0f ? Normalize(Before) * Length : WayOut;
    }

    // Both ends of the curve lean into the bend, and keep their lengths.
    const Vector4 Bend = (WayOut - WayIn) * kHalf;
    const Vector4 Leaving = Normalize(WayIn + Bend) * GetLength(WayIn);
    const Vector4 Arriving = Normalize(WayOut + Bend) * GetLength(WayOut);

    for (uint32_t Step = 1; Step <= Steps; ++Step)
    {
        const float T = static_cast<float>(Step) * (1.0f / static_cast<float>(Steps));
        const float T2 = T * T;
        const float T3 = T2 * T;
        const Vector4 Between = LastSide + (Side - LastSide) * T;

        Target.m_Points.Add(Leaving * (T3 - (T2 + T2) + T) + Last * (T3 + T3 - T2 * 3.0f + 1.0f) + Place * (T2 * 3.0f - (T3 + T3)) +
                            Arriving * (T3 - T2));
        Target.m_Sides.Add(GetLength(Between) > 0.0f ? Normalize(Between) : Side);
    }
}

void CEffectTraceParts::OnMoved(CParticleStatus& Particle, float Seconds)
{
    static constexpr float kRounding = 0.5f;

    Trace& Target = m_Traces[GetIndex(Particle)];
    Vector4 Place;
    Vector4 Side;
    GetPoint(Particle, Place, Side);

    m_WobbleTime += Seconds;
    ++Target.m_FrameCount;

    // While the effect ends, a stripe that stands still stays as it is, and some stay in any case.
    const bool bStays = m_Particle.m_bStripeStays != 0 && Target.m_Points.GetCount() > 2;

    if (m_Effect.IsStopped() && (bStays || !IsNotZero(Place - Target.m_Points.GetNewest())))
    {
        return;
    }

    if (Seconds <= 0.0f || m_Effect.GetSpeed() <= 0.0f)
    {
        return;
    }

    // A slow effect leaves its points after more frames.
    const int32_t Frames = std::max(1, static_cast<int32_t>(1.0f / m_Effect.GetSpeed() + kRounding));

    if (Target.m_FrameCount % (Frames * (m_Particle.m_StripeInterval + 1)) != 0)
    {
        Target.m_Points.ReplaceNewest(Place);
        Target.m_Sides.ReplaceNewest(Side);
    }
    else if (m_Particle.m_StripeSmoothing > 0)
    {
        AddSmoothly(Target, Place, Side, static_cast<uint32_t>(m_Particle.m_StripeSmoothing) + 1);
    }
    else
    {
        Target.m_Points.Add(Place);
        Target.m_Sides.Add(Side);
    }
}

Vector4 CEffectTraceParts::GetWobble(uint16_t Random, uint32_t FromEnd) const noexcept
{
    static constexpr uint32_t kStrengths = 40; // 0.8 to 1.19, by the particle
    static constexpr uint32_t kLeastStrength = 80;
    static constexpr float kPerStrength = 0.01f;
    static constexpr float kSpeedUnit = 0.5f;
    static constexpr float kWaveUnit = 0.003f;
    static constexpr float kWidthUnit = 0.006f;
    static constexpr float kTurnUnit = 0.0005f;
    static constexpr float kPhaseUnit = 0.0001f;

    const float Strength = static_cast<float>(Random % kStrengths + kLeastStrength) * kPerStrength;
    const float Phase = static_cast<float>(Random) * kPhaseUnit;
    const auto Place = static_cast<float>(FromEnd);
    const int32_t Speed = std::max(1, static_cast<int32_t>(m_Particle.m_WobbleSpeed * kSpeedUnit * Strength));

    // It swings along an axis that turns about the emitter's own z.
    const float Angle = WrapAngle(Place * (m_Particle.m_WobbleTurn * kTurnUnit) + Phase);
    const K_MATH::CQuaternion Turn = { m_World.m_Rows[0][2] * std::sin(Angle / 2.0f), m_World.m_Rows[1][2] * std::sin(Angle / 2.0f),
                                       m_World.m_Rows[2][2] * std::sin(Angle / 2.0f), std::cos(Angle / 2.0f) };
    const Vector4 Axis = TransformDirection(K_MATH::MakeTransform({}, Turn, 1.0f), { 0.0f, 1.0f, 0.0f, 0.0f });

    const float Swing = std::sin(static_cast<float>((Random & 1) != 0 ? -Speed : Speed) * m_WobbleTime + Phase +
                                 Place * (m_Particle.m_WobbleWaves * kWaveUnit * Strength));

    return Axis * (Swing * (Place * (m_Particle.m_WobbleWidth * kWidthUnit * Strength)));
}

Vector4 CEffectTraceParts::GetDrawnPoint(const Stripe& Source, uint32_t Number) const noexcept
{
    static constexpr float kLeastWobble = 0.001f; // 0x140ABDC10

    const CRingBuff& Points = Source.m_Trace.m_Points;
    Vector4 Place = Points.Get(Number);

    if (m_Particle.m_bStripeFollows != 0)
    {
        Place = TransformPoint(m_Effect.GetTransform(), Place);
    }

    return m_Particle.m_WobbleWidth > kLeastWobble ? Place + GetWobble(Source.m_Random, Points.GetCount() - 1 - Number) : Place;
}

bool CEffectTraceParts::GetHalfCut(const Stripe& Source, uint32_t Number, const Vector4& Way, Vector4& Half) const noexcept
{
    static constexpr float kTwistFrames = 30.0f; // in a second
    static constexpr float kTwistUnit = 0.05f;

    if (m_Particle.m_Facing >= 0)
    {
        const Vector4 Across = Cross(Way, Source.m_ToCamera);
        Half = Normalize(Across) * Source.m_Width;

        return GetLength(Across) > 0.0f;
    }

    if (m_Particle.m_StripeTwist > 0.0f)
    {
        const float Angle = (static_cast<float>(Number - 1) + m_Time * kTwistFrames) * kTwistUnit * m_Particle.m_StripeTwist;
        Half = { std::sin(Angle) * -Source.m_Width, std::cos(Angle) * -Source.m_Width, 0.0f, 0.0f };
    }
    else
    {
        Half = Source.m_Trace.m_Sides.Get(Number) * Source.m_Width;
    }

    return true;
}

void CEffectTraceParts::SetTexture(TextureArea& Area, const TextureArea& Whole, uint32_t Number, uint32_t Count, bool bFirst) const noexcept
{
    const float Height = Whole.m_Bottom - Whole.m_Top;

    if (m_Particle.m_Kind == ParticleRecord::Kind_Trace5)
    {
        // The whole texture once along the stripe, or more often.
        const float PerQuad = 1.0f / static_cast<float>(Count - 1);
        const float Rate = m_Particle.m_StripeTextureRate + 1.0f;
        const float Top = (static_cast<float>(Count - 1 - Number) * PerQuad * Height + Whole.m_Top) * Rate;
        Area.m_Bottom = bFirst ? PerQuad * Height * Rate + Top : Area.m_Top;
        Area.m_Top = Top;

        return;
    }

    // Three parts one above the other: the head, a middle that all quads but two have, and the end.
    static constexpr float kPart = 0.33333333f;
    const float Third = Height * kPart;
    const float First = Number == Count - 1 ? 0.0f : Number == 1 ? 2.0f : 1.0f;
    Area.m_Top = Whole.m_Top + Third * First;
    Area.m_Bottom = Whole.m_Top + Third * (First + 1.0f);
}

void CEffectTraceParts::DrawStripe(const CParticleStatus& Particle, const Vector4& Color, const EffectRunKind& Kind,
                                   EffectDrawList& List) const
{
    const Trace& Source = m_Traces[GetIndex(Particle)];
    const uint32_t Count = Source.m_Points.GetCount();

    if (Count < 2)
    {
        return;
    }

    const CMatrix& Camera = m_Manager.GetCameraTransform();
    const float Width = m_Effect.GetScale().m_X * Particle.m_Size[1];
    Stripe Current = { Source, Particle.m_Random, Width, { Camera.m_Rows[0][2], Camera.m_Rows[1][2], Camera.m_Rows[2][2], 0.0f } };

    const eft::CurveRecord* const WidthCurve = GetCurve(m_Particle.m_StripeWidthCurve);
    const eft::CurveRecord* const OpacityCurve = GetCurve(m_Particle.m_StripeOpacityCurve);
    const eft::ColorRecord* const Colors = m_File.GetColors(m_Particle.m_StripeColors);
    const TextureArea Whole = GetTexturePlace(Particle).m_Now;
    TextureArea Area = Whole;
    Vector4 Before = GetDrawnPoint(Current, 0);
    Vector4 ColorNow = Color;
    Vector4 ColorBefore = Color;
    Cut CutBefore;
    bool bFirst = true;

    for (uint32_t Number = 1; Number < Count; ++Number)
    {
        const CurvePlace Place =
            CurvePlace::Make(static_cast<float>(Count - 1 - Number) * (1.0f / static_cast<float>(Count - 1)) * CurvePlace::kLastSample);

        if (WidthCurve != nullptr)
        {
            Current.m_Width = Width * Evaluate(*WidthCurve, Place);
        }

        const Vector4 Now = GetDrawnPoint(Current, Number);
        Vector4 Half;

        if (!GetHalfCut(Current, Number, Now - Before, Half))
        {
            continue;
        }

        const Cut CutNow = { Now - Half, Now + Half };

        if (bFirst)
        {
            CutBefore = { Before - Half, Before + Half };
        }

        SetTexture(Area, Whole, Number, Count, bFirst);

        if (Colors != nullptr)
        {
            ColorNow = Evaluate(*Colors, Place) * Color;
            ColorNow.m_W = Color.m_W;
        }

        if (OpacityCurve != nullptr)
        {
            // More than opaque is brighter. Without colours of its own the stripe keeps that for the next quads, in retail too.
            const float Opacity = Evaluate(*OpacityCurve, Place) * Color.m_W;
            ColorNow = Opacity > 1.0f ? ColorNow * Opacity : ColorNow;
            ColorNow.m_W = std::min(Opacity, 1.0f);
            ColorBefore = bFirst ? ColorNow : ColorBefore;
        }

        AddQuad({ { CutBefore.m_Left, CutNow.m_Left, CutBefore.m_Right, CutNow.m_Right }, ColorBefore, ColorNow, Area }, Kind, List);

        CutBefore = CutNow;
        ColorBefore = ColorNow;
        Before = Now;
        bFirst = false;
    }
}

void CEffectTraceParts::DrawParticles(const Vector4& EffectColor, const EffectRunKind& Kind, EffectDrawList& List)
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
