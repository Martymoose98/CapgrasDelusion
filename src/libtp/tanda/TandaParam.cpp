#include "libtp/tanda/TandaParam.h"

#include <algorithm>
#include <iterator>

namespace tp::tanda
{

static bool IsNameInside(const xon::hash_utf8_ptr& Name, const capgras::ByteRange& Bytes) noexcept
{
    return Name.m_Text.Get() == nullptr || Bytes.ContainsText(Name.m_Text.Get());
}

/** @brief What stands behind the layer, by its type. */
static bool IsSourceInside(const Layer& Value, const capgras::ByteRange& Bytes) noexcept
{
    if (Value.m_Type == LayerType::Sprite || Value.m_Type == LayerType::Composition)
    {
        const NamedSource& Source = Value.GetSource<NamedSource>();

        return Bytes.Contains(&Source, sizeof(Source)) && IsNameInside(Source, Bytes);
    }

    if (Value.m_Type == LayerType::Text)
    {
        const TextSource& Source = Value.GetSource<TextSource>();

        return Bytes.Contains(&Source, sizeof(Source)) && Bytes.ContainsText(Source.m_Text.Get());
    }

    if (Value.m_Type == LayerType::SpriteShape)
    {
        const SpriteShapeSource& Source = Value.GetSource<SpriteShapeSource>();
        const auto IsKeyInside = [&Bytes](const SpriteShapeKey& Key) { return Key.m_Points.IsInside(Bytes); };

        return Bytes.Contains(&Source, sizeof(Source)) && IsNameInside(Source.m_SpriteName, Bytes) && Source.m_Path.IsInside(Bytes) &&
               std::all_of(Source.m_Path.Get().begin(), Source.m_Path.Get().end(), IsKeyInside);
    }

    if (Value.m_Type != LayerType::Shape)
    {
        return true;
    }

    const ShapeSource& Source = Value.GetSource<ShapeSource>();

    if (!Bytes.Contains(&Source, sizeof(Source)) || !Source.m_Path.IsInside(Bytes) || !Source.m_OutlineColor.IsInside(Bytes) ||
        !Source.m_OutlineWidth.IsInside(Bytes) || !Source.m_FillColor.IsInside(Bytes))
    {
        return false;
    }

    for (const SpriteShapeKey& Key : Source.m_Path.Get())
    {
        if (!Key.m_Points.IsInside(Bytes))
        {
            return false;
        }
    }

    return true;
}

/** @brief What an overlay, a glow and a shadow have in common. */
template <typename Effect>
static bool HasColorInside(const Effect& Value, const capgras::ByteRange& Bytes) noexcept
{
    return Bytes.Contains(&Value, sizeof(Value)) && Value.m_BlendMode.IsInside(Bytes) && Value.m_Color.IsInside(Bytes) &&
           Value.m_Strength.IsInside(Bytes);
}

/** @brief Those that are read. @param Kind where the effect begins */
static bool IsEffectInside(const uint32_t& Kind, const capgras::ByteRange& Bytes) noexcept
{
    switch (static_cast<EffectType>(Kind))
    {
    case EffectType::Mask:
    {
        const LayerMask& Mask = *reinterpret_cast<const LayerMask*>(&Kind);
        const auto IsKeyInside = [&Bytes](const SpriteShapeKey& Key) { return Key.m_Points.IsInside(Bytes); };

        return Bytes.Contains(&Mask, sizeof(Mask)) && Mask.m_Path.IsInside(Bytes) && std::ranges::all_of(Mask.m_Path.Get(), IsKeyInside);
    }

    case EffectType::ColorOverlay:
        return HasColorInside(*reinterpret_cast<const ColorOverlay*>(&Kind), Bytes);

    case EffectType::OuterGlow:
    {
        const OuterGlow& Glow = *reinterpret_cast<const OuterGlow*>(&Kind);

        return HasColorInside(Glow, Bytes) && Glow.m_Spread.IsInside(Bytes) && Glow.m_Size.IsInside(Bytes);
    }

    case EffectType::DropShadow:
    {
        const DropShadow& Shadow = *reinterpret_cast<const DropShadow*>(&Kind);

        return HasColorInside(Shadow, Bytes) && Shadow.m_Spread.IsInside(Bytes) && Shadow.m_Size.IsInside(Bytes) &&
               Shadow.m_Distance.IsInside(Bytes) && Shadow.m_Angle.IsInside(Bytes);
    }

    default:
        return true;
    }
}

static bool IsLayerInside(const Layer& Value, const capgras::ByteRange& Bytes) noexcept
{
    const Transform* Properties = Value.m_Transform.Get();

    if (!Bytes.Contains(&Value, sizeof(Value)) || !IsNameInside(Value.m_Name, Bytes) || !IsNameInside(Value.m_ParentName, Bytes) ||
        !Bytes.Contains(Properties, sizeof(Transform)) || !Value.m_Effects.IsInside(Bytes))
    {
        return false;
    }

    for (const fnd::RelPtr<uint32_t>& Effect : Value.m_Effects.Get())
    {
        if (!Bytes.Contains(Effect.Get(), sizeof(uint32_t)))
        {
            return false;
        }

        if (!IsEffectInside(*Effect.Get(), Bytes))
        {
            return false;
        }
    }

    return IsSourceInside(Value, Bytes) && Properties->m_Anchor.IsInside(Bytes) && Properties->m_Position.IsInside(Bytes) &&
           Properties->m_PositionX.IsInside(Bytes) && Properties->m_PositionY.IsInside(Bytes) && Properties->m_Scale.IsInside(Bytes) &&
           Properties->m_Rotation.IsInside(Bytes) && Properties->m_Opacity.IsInside(Bytes);
}

bool IsIntact(const tpTandaParam& Param, const capgras::ByteRange& Bytes) noexcept
{
    if (!Param.m_Compositions.IsInside(Bytes) || !Param.m_Sprites.IsInside(Bytes))
    {
        return false;
    }

    for (const Sprite& Picture : Param.m_Sprites.Get())
    {
        if (!IsNameInside(Picture.m_Name, Bytes) || !IsNameInside(Picture.m_TextureName, Bytes))
        {
            return false;
        }
    }

    for (const Composition& Scene : Param.m_Compositions.Get())
    {
        if (!IsNameInside(Scene.m_Name, Bytes) || !Scene.m_Markers.IsInside(Bytes) || !Scene.m_Layers.IsInside(Bytes))
        {
            return false;
        }

        for (const Marker& Moment : Scene.m_Markers.Get())
        {
            if (!IsNameInside(Moment.m_Name, Bytes) || !IsNameInside(Moment.m_NextName, Bytes))
            {
                return false;
            }
        }

        for (const fnd::RelPtr<Layer>& Entry : Scene.m_Layers.Get())
        {
            if (!IsLayerInside(*Entry.Get(), Bytes))
            {
                return false;
            }
        }
    }

    return true;
}

/** @brief The key at or before a time, or the first, and the one after it, or null. */
template <typename Key>
static const Key* FindKeys(std::span<const Key> Keys, float Time, const Key*& Next) noexcept
{
    Next = nullptr;

    if (Keys.empty())
    {
        return nullptr;
    }

    size_t Index = 0;

    while (Index < Keys.size() && Time >= Keys[Index].m_Time)
    {
        ++Index;
    }

    if (Index == 0)
    {
        return &Keys.front();
    }

    Next = Index < Keys.size() ? &Keys[Index] : nullptr;

    return &Keys[Index - 1];
}

/** @brief Between two values, T from 0 to 1. A curve whose controls lie on its ends is a straight line, as in retail. */
static float Interpolate(Interpolation Mode, float T, float From, float ControlOut, float ControlIn, float To) noexcept
{
    static constexpr float kInnerWeight = 3.0f; // of a cubic Bezier curve's two inner points

    const float S = 1.0f - T;

    if (Mode == Interpolation::Linear || (From == ControlOut && To == ControlIn))
    {
        return S * From + T * To;
    }

    return S * S * S * From + kInnerWeight * S * S * T * ControlOut + kInnerWeight * S * T * T * ControlIn + T * T * T * To;
}

static bool IsMoving(Interpolation Mode) noexcept
{
    return Mode == Interpolation::Linear || Mode == Interpolation::Bezier;
}

uint8_t Evaluate(const Table<ModeKey>& Track, float Time) noexcept
{
    const ModeKey* Next = nullptr;
    const ModeKey* const pKey = FindKeys(Track.Get(), Time, Next);

    return pKey != nullptr ? pKey->m_Mode : 0;
}

float Evaluate(const Table<ScalarKey>& Track, float Time) noexcept
{
    const ScalarKey* Next = nullptr;
    const ScalarKey* Key = FindKeys(Track.Get(), Time, Next);

    if (Key == nullptr)
    {
        return 0.0f;
    }

    if (Next == nullptr || !IsMoving(Key->m_Interpolation))
    {
        return Key->m_Value;
    }

    const float T = (Time - Key->m_Time) / (Next->m_Time - Key->m_Time);

    return Interpolate(Key->m_Interpolation, T, Key->m_Value, Key->m_ControlOut, Next->m_ControlIn, Next->m_Value);
}

void Evaluate(const Table<ColorKey>& Track, float Time, float (&Color)[3]) noexcept
{
    const ColorKey* Next = nullptr;
    const ColorKey* Key = FindKeys(Track.Get(), Time, Next);

    for (size_t Channel = 0; Channel < std::size(Color); ++Channel)
    {
        Color[Channel] = Key != nullptr ? Key->m_Value[Channel] : 0.0f;

        if (Next != nullptr && Key->m_Interpolation == Interpolation::Linear && Time >= Key->m_Time)
        {
            const float T = (Time - Key->m_Time) / (Next->m_Time - Key->m_Time);
            Color[Channel] += (Next->m_Value[Channel] - Color[Channel]) * T;
        }
    }
}

Vector2 Evaluate(const Table<VectorKey>& Track, float Time) noexcept
{
    const VectorKey* Next = nullptr;
    const VectorKey* Key = FindKeys(Track.Get(), Time, Next);

    if (Key == nullptr)
    {
        return {};
    }

    if (Next == nullptr || !IsMoving(Key->m_Interpolation))
    {
        return { Key->m_Value[0], Key->m_Value[1] };
    }

    const float T = (Time - Key->m_Time) / (Next->m_Time - Key->m_Time);
    const auto Along = [Key, Next, T](size_t Axis)
    {
        return Interpolate(Key->m_Interpolation, T, Key->m_Value[Axis], Key->m_ControlOut[Axis], Next->m_ControlIn[Axis],
                           Next->m_Value[Axis]);
    };

    return { Along(0), Along(1) };
}

} // namespace tp::tanda
