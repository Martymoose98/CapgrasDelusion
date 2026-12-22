#pragma once

#include <cstdint>
#include <span>

#include "capgras/ByteRange.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/xon/Bxon.h"

/**
 * @brief The payload of a .tanda file: 2D compositions of layers whose properties change over time, in the manner of After Effects.
 * tpTandaParam and its type id are retail's (0x1408CBA90, read); the parts have no type information, so their names are ours. The
 * layout is measured on the files and read in the functions that follow each pointer; docs/formats/tanda.md has both.
 */
namespace tp::tanda
{

/** @brief How a value moves from one key to the next (0x140064130 and 0x1408DEB60, read). */
enum class Interpolation : uint8_t
{
    Hold = 0,
    Linear = 1,
    Bezier = 2,
    HoldAlso = 3, // another way of saying Hold; what the difference is for is not known
};

/** @brief A number at a time. The controls are values too: the inner two points of a cubic Bezier curve, evenly spaced in time. */
struct ScalarKey
{
    float m_Time;
    float m_Value;
    float m_ControlIn;  // before this key
    float m_ControlOut; // after it
    Interpolation m_Interpolation;
    uint8_t m_Padding[3];
};

/** @brief A pair of numbers at a time. */
struct VectorKey
{
    float m_Time;
    float m_Value[2];
    float m_ControlIn[2];
    float m_ControlOut[2];
    Interpolation m_Interpolation;
    uint8_t m_Padding[3];
};

/** @brief A colour at a time. It only holds or moves in a straight line (0x140063F30, read). */
struct ColorKey
{
    float m_Time;
    float m_Value[3];
    Interpolation m_Interpolation;
    uint8_t m_Padding[3];
};

static_assert(sizeof(ScalarKey) == 20);
static_assert(sizeof(VectorKey) == 32);
static_assert(sizeof(ColorKey) == 20);

/** @brief A count and the first element: the shape of every table in the file. */
template <typename T>
struct Table
{
    uint32_t m_Count;
    fnd::RelPtr<T> m_First;

    std::span<const T> Get(void) const noexcept { return { m_First.Get(), m_First.Get() != nullptr ? m_Count : 0 }; }
    bool IsInside(const capgras::ByteRange& Bytes) const noexcept { return Bytes.ContainsArray(m_First.Get(), m_Count); }
};

/** @brief The properties of a layer. The order is read in 0x1408DEAE0 and in the five functions from 0x1408DEE40 on. */
struct Transform
{
    uint32_t m_Unknown;
    Table<VectorKey> m_Anchor;
    Table<VectorKey> m_Position;
    Table<ScalarKey> m_PositionX; // these two only when m_Position is empty
    Table<ScalarKey> m_PositionY;
    Table<VectorKey> m_Scale;
    Table<ScalarKey> m_Rotation; // radians
    Table<ScalarKey> m_Opacity;  // 0 to 1
};

static_assert(sizeof(Transform) == 60);

/** @brief The kinds of layers, as the game's own type information numbers them (tpTandaLayerSprite and so on, 0x14003A8D7, read). */
enum class LayerType : uint32_t
{
    Sprite = 1,
    SpriteShape = 2,
    Text = 3,
    Composition = 4,
    Shape = 5,
};

/** @brief What can be done to a layer, numbered in the same place (tpTandaExMask and so on, 0x14003A640, read). */
enum class EffectType : uint32_t
{
    Mask = 1, // cut along an outline that moves
    HueSaturation = 2,
    ColorOverlay = 3,
    OuterGlow = 4,
    Gradient = 5,
    DropShadow = 6,
};

/** @brief A value that jumps from key to key. 0x14005B250 (read). */
struct ModeKey
{
    float m_Time;
    uint8_t m_Mode;
    uint8_t m_Padding[3];
};

static_assert(sizeof(ModeKey) == 8);

/** @brief A colour over the whole layer. */
struct ColorOverlay
{
    EffectType m_Type;
    Table<ModeKey> m_BlendMode;
    Table<ColorKey> m_Color;
    Table<ScalarKey> m_Strength;
};

static_assert(sizeof(ColorOverlay) == 28);

/** @brief A soft edge around the letters of a text, below them. In all files only texts have one, as for the shadow (measured). */
struct OuterGlow
{
    EffectType m_Type;
    Table<ModeKey> m_BlendMode;
    Table<ScalarKey> m_Strength;
    Table<ColorKey> m_Color;
    Table<ScalarKey> m_Spread; // +0x1C, 0 to 1: how much of it is whole before it fades
    Table<ScalarKey> m_Size;   // +0x24, in the font's own pixels
};

static_assert(sizeof(OuterGlow) == 44);

/** @brief The same, moved a little. */
struct DropShadow
{
    EffectType m_Type;
    Table<ModeKey> m_BlendMode;
    Table<ScalarKey> m_Strength;
    Table<ColorKey> m_Color;
    Table<ScalarKey> m_Spread;
    Table<ScalarKey> m_Size;
    Table<ScalarKey> m_Distance; // +0x2C
    Table<ScalarKey> m_Angle;    // +0x34, degrees: where the light comes from
};

static_assert(sizeof(DropShadow) == 60);

/** @brief One layer; what it shows follows it, by type. The first layer of a composition is the topmost. */
struct Layer
{
    LayerType m_Type;
    xon::hash_utf8_ptr m_Name;
    xon::hash_utf8_ptr m_ParentName; // another layer of the composition that this one moves with; hash 0 for none
    float m_Start;                   // it exists only between these two times
    float m_End;
    uint16_t m_Width;
    uint16_t m_Height;
    uint8_t m_BlendMode;
    uint8_t m_Padding[3];
    fnd::RelPtr<Transform> m_Transform;
    Table<fnd::RelPtr<uint32_t>> m_Effects; // each starts with its kind

    template <typename T>
    const T& GetSource(void) const noexcept
    {
        return *reinterpret_cast<const T*>(this + 1);
    }
};

static_assert(sizeof(Layer) == 48);

/** @brief Behind a sprite's and a composition's layer: its name in this file. */
using NamedSource = xon::hash_utf8_ptr;

/** @brief The corners round what is seen of a picture, at a time. */
struct SpriteShapeKey
{
    float m_Time;
    Table<float[2]> m_Points;
};

static_assert(sizeof(SpriteShapeKey) == 12);

/** @brief The effect that cuts a layer along an outline, with all that is in it. Measured in battle.tanda. */
struct LayerMask
{
    EffectType m_Type;
    Table<SpriteShapeKey> m_Path;
};

static_assert(sizeof(LayerMask) == 12);

/** @brief Behind a sprite shape's layer: a picture and an outline that moves over it. Measured in decision_line. */
struct SpriteShapeSource
{
    xon::hash_utf8_ptr m_SpriteName;
    Table<SpriteShapeKey> m_Path;
};

static_assert(sizeof(SpriteShapeSource) == 16);

/** @brief The corners of a shape at a time. */
struct PathKey
{
    float m_Time;
    Table<float[2]> m_Points;
};

static_assert(sizeof(PathKey) == 12); // measured where a shape moves; behind a single key comes padding

/** @brief Behind a shape's layer (0x140877050, 0x1408771E0, 0x140876F30, read). It is filled, or outlined when it has no fill. */
struct ShapeSource
{
    uint32_t m_Kind_maybe;
    Table<PathKey> m_Path;
    Table<ColorKey> m_OutlineColor;
    Table<ScalarKey> m_OutlineWidth;
    Table<ColorKey> m_FillColor;
};

static_assert(sizeof(ShapeSource) == 36);

enum class TextAlignX : uint8_t
{
    Left = 0,
    Right = 1,
    Center = 2, // 3 to 5 spread the letters over the box
};

enum class TextAlignY : uint8_t
{
    Top = 0,
    Middle = 1,
    Bottom = 2,
};

/** @brief Behind a text's layer (0x14005CAE0, 0x14005BD90, 0x1400669C0, read). */
struct TextSource
{
    fnd::RelPtr<char> m_Text; // what the artist saw; the game mostly shows another one
    xon::hash_utf8_ptr m_FontName;
    float m_Color[3];
    float m_OutlineColor[3];
    float m_BoxX; // from the layer's own zero
    float m_BoxY;
    float m_BoxWidth;
    float m_BoxHeight;
    float m_ScaleX; // of the letters, not of the space between them
    float m_ScaleY;
    int16_t m_Tracking;   // space between letters, in 2000ths of their width
    int16_t m_LineHeight; // 0: 1.2 times the size
    uint8_t m_Size;
    uint8_t m_OutlineWidth; // in pixels
    TextAlignX m_AlignX;
    TextAlignY m_AlignY;
    uint8_t m_Unknown[3];
    bool m_bHasBox;
};

static_assert(sizeof(TextSource) == 72);

/** @brief A named time, and the name of the marker that follows it when its stretch is over. */
struct Marker
{
    xon::hash_utf8_ptr m_Name;
    xon::hash_utf8_ptr m_NextName;
    float m_Time;
};

static_assert(sizeof(Marker) == 20);

struct Composition
{
    xon::hash_utf8_ptr m_Name;
    float m_Start; // read as the start of the loop in 0x1407F2030; always 0
    float m_End;
    uint16_t m_Width;
    uint16_t m_Height;
    Table<Marker> m_Markers;
    Table<fnd::RelPtr<Layer>> m_Layers;
};

static_assert(sizeof(Composition) == 36);

/** @brief A rectangle of a texture. */
struct Sprite
{
    xon::hash_utf8_ptr m_Name;
    xon::hash_utf8_ptr m_TextureName; // a file of the same PACK
    float m_Left;                     // texture coordinates
    float m_Top;
    float m_Right;
    float m_Bottom;
    float m_Advance;                  // these three for a picture inside a text: how far the pen goes (0x14005BD90, read)
    float m_OriginX;                  // and which point of the picture lies on the line, at the pen (0x140059690, read)
    float m_OriginY;
    uint16_t m_Width;
    uint16_t m_Height;
};

static_assert(sizeof(Sprite) == 48);

struct tpTandaParam
{
    static constexpr uint32_t kTypeId = 0x79C174F6;

    Table<Composition> m_Compositions;
    Table<Sprite> m_Sprites;
};

/** @brief Whether everything the document points at lies inside Bytes. Ours: retail follows every pointer unchecked. */
bool IsIntact(const tpTandaParam& Param, const capgras::ByteRange& Bytes) noexcept;

/** @brief A track's value at a time: the first key's before it, the last key's after it. 0x140064130 (read); 0 for an empty track. */
float Evaluate(const Table<ScalarKey>& Track, float Time) noexcept;

/** @brief The mode of the last key that is not after the time, or of the first; 0 without keys. */
uint8_t Evaluate(const Table<ModeKey>& Track, float Time) noexcept;

/** @brief Red, green and blue at a time. 0x140063F30 (read). */
void Evaluate(const Table<ColorKey>& Track, float Time, float (&Color)[3]) noexcept;

/** @brief A pair of numbers. */
struct Vector2
{
    float m_X = 0.0f;
    float m_Y = 0.0f;
};

/** @brief 0x1408DEB60 (read). Retail leaves the result unset for an empty track; ours is 0. */
Vector2 Evaluate(const Table<VectorKey>& Track, float Time) noexcept;

} // namespace tp::tanda
