#include "enlighten/PreparedLight.h"

#include <cmath>

namespace Enlighten
{

static constexpr float kSmallestDifference = 0.001f; // of two cosines, before something is divided by it

// 0x145144CF0: what a light without shadows reads
alignas(16) static constexpr uint8_t kAllLit[16] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
                                                     0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };

PreparedLight::PreparedLight(const InputLightBase& Light) noexcept
    : m_Type(Light.m_Type), m_bAlwaysSolve(Light.m_bAlwaysSolve), m_Unknown05{}, m_Unknown08(0)
{
}

LightVisibility::LightVisibility(const uint8_t* Data) noexcept
    : m_Data(Data != nullptr ? Data : kAllLit), m_IndexMask(Data != nullptr ? UINT32_MAX : 0), m_Unknown0C(0)
{
}

// ---- what the kinds have in common ---------------------------------------------------------------------------------

/** @brief 1 / (range - start), or 1 for a light that does not fade. */
static Float4 GetFadeScale(float FadeStart, float Range) noexcept
{
    return Float4::Splat(Range > FadeStart ? 1.0f / (Range - FadeStart) : 1.0f);
}

static Float4 GetFalloff(float FadeStart, float Range) noexcept
{
    return Float4::Splat((Range / FadeStart) * (Range / FadeStart));
}

static Float4 GetSquare(float Value) noexcept
{
    return Float4::Splat(Value) * Float4::Splat(Value);
}

Float4 ConeTable::GetStep(Float4 OuterCosine) noexcept
{
    static constexpr float kStepScale = 1.0f / static_cast<float>(kSteps - 1);

    return Max((Float4::Splat(1.0f) - OuterCosine) * Float4::Splat(kStepScale), Float4::Splat(kSmallestDifference));
}

void ConeTable::Fill(Float4 OuterCosine, Float4 InnerCosine) noexcept
{
    const Float4 One = Float4::Splat(1.0f);
    const Float4 MinusOuter = Float4::Zero() - OuterCosine;
    const Float4 Scale = ReciprocalEstimate(Max(InnerCosine - OuterCosine, Float4::Splat(kSmallestDifference)));
    const Float4 Step = GetStep(OuterCosine);
    Float4 Cosine = OuterCosine;

    m_Values[0] = Float4::Zero();

    for (size_t Index = 1; Index <= kSteps; ++Index)
    {
        const Float4 Part = (MinusOuter + Cosine) * Scale;
        m_Values[Index] = Select(IsLess(Cosine, InnerCosine), Part * Part, One);
        Cosine = Cosine + Step;
    }
}

// ---- the kinds -----------------------------------------------------------------------------------------------------

PreparedSpotlight::PreparedSpotlight(const InputSpotlight& Light, const uint8_t* Visibility) noexcept
    : PreparedLight(Light), m_Visibility(Visibility)
{
    m_Position = KeepXyz(Float4::Load(Light.m_Position));
    m_Direction = KeepXyz(Float4::Load(Light.m_Direction));
    m_FadeStart = Float4::Splat(Light.m_FadeStart);
    m_OuterCosine = Float4::Splat(cosf(Light.m_OuterAngle * 0.5f));
    m_MinusOuterSine = Float4::Splat(sinf(Light.m_OuterAngle * -0.5f));
    m_Colour = Float4::Load(Light.m_Colour);
    m_RangeSquared = GetSquare(Light.m_Range);
    m_FadeScale = GetFadeScale(Light.m_FadeStart, Light.m_Range);
    m_Falloff = GetFalloff(Light.m_FadeStart, Light.m_Range);

    m_TableScale = ReciprocalEstimate(ConeTable::GetStep(m_OuterCosine));
    m_TableOffset = m_TableScale * (Float4::Zero() - m_OuterCosine) + Float4::Splat(1.0f);
    m_Cone.Fill(m_OuterCosine, Float4::Splat(cosf(Light.m_InnerAngle * 0.5f)));

    // The box holds the sphere around the light, cut down to where the cone can reach. Its end is taken as an arc's length, not a sine's.
    const Float4 Range = Float4::Splat(Light.m_Range);
    const Float4 Spread = KeepXyz(Float4::Splat(Light.m_Range * Light.m_OuterAngle * 0.5f));
    const Float4 SphereMin = KeepXyz(m_Position - Range);
    const Float4 SphereMax = KeepXyz(m_Position + Range);
    const Float4 End = m_Direction * Range + m_Position;
    const Float4 BoxMin = Max(SphereMin, Min(m_Position, End - Spread));

    m_BoxMin = KeepXyz(BoxMin);
    m_BoxMax = KeepXyz(Max(Min(SphereMax, Max(m_Position, End + Spread)), BoxMin));
}

PreparedPointLight::PreparedPointLight(const InputPointLight& Light, const uint8_t* Visibility) noexcept
    : PreparedLight(Light), m_Visibility(Visibility)
{
    const Float4 Range = Float4::Splat(Light.m_Range);

    m_Position = KeepXyz(Float4::Load(Light.m_Position));
    m_Colour = Float4::Load(Light.m_Colour);
    m_RangeSquared = GetSquare(Light.m_Range);
    m_FadeStart = Float4::Splat(Light.m_FadeStart);
    m_BoxMin = KeepXyz(m_Position - Range);
    m_BoxMax = Max(KeepXyz(m_Position + Range), m_BoxMin);
    m_FadeScale = GetFadeScale(Light.m_FadeStart, Light.m_Range);
    m_Falloff = GetFalloff(Light.m_FadeStart, Light.m_Range);
}

PreparedDirectionalLight::PreparedDirectionalLight(const InputDirectionalLight& Light, const uint8_t* Visibility) noexcept
    : PreparedLight(Light), m_Direction(Float4::Load(Light.m_Direction)), m_Colour(Float4::Load(Light.m_Colour)),
      m_ClusterVisibilityMask(Light.m_ClusterVisibilityMask), m_Unknown3C(0), m_Unknown44{}
{
    const LightVisibility Shadow(Visibility);

    m_VisibilityData = Shadow.m_Data;
    m_VisibilityIndexMask = Shadow.m_IndexMask;
}

PreparedRectangleLight::PreparedRectangleLight(const InputRectangleLight& Light, const uint8_t* Visibility) noexcept
    : PreparedLight(Light), m_Position(KeepXyz(Float4::Load(Light.m_Position))), m_Colour(Float4::Load(Light.m_Colour)),
      m_Forward(KeepXyz(Float4::Load(Light.m_Forward))), m_Up(KeepXyz(Float4::Load(Light.m_Up))),
      m_Right(KeepXyz(Float4::Load(Light.m_Right))), m_Width(Light.m_Width), m_Height(Light.m_Height), m_Visibility(Visibility),
      m_Unknown78(0)
{
}

// ---- the pyramid ---------------------------------------------------------------------------------------------------

/** @brief Four rows; a point is a row in front of it. */
struct Matrix4
{
    Float4 m_Rows[4];

    Float4 Transform(Float4 Row) const noexcept
    {
        return Row.Splat<1>() * m_Rows[1] + Row.Splat<0>() * m_Rows[0] + Row.Splat<2>() * m_Rows[2] + Row.Splat<3>() * m_Rows[3];
    }

    Matrix4 operator*(const Matrix4& Next) const noexcept
    {
        return { { Next.Transform(m_Rows[0]), Next.Transform(m_Rows[1]), Next.Transform(m_Rows[2]), Next.Transform(m_Rows[3]) } };
    }

    Matrix4 GetTransposed(void) const noexcept
    {
        Matrix4 Turned = *this;
        _MM_TRANSPOSE4_PS(Turned.m_Rows[0].m_Value, Turned.m_Rows[1].m_Value, Turned.m_Rows[2].m_Value, Turned.m_Rows[3].m_Value);

        return Turned;
    }
};

struct PyramidAngles
{
    Float4 m_Sines; // w: of the angle between the middle and an edge of the pyramid
    Float4 m_Cosines;
    Float4 m_Tangents;
};

/** @brief The first half of 0x14077AB20 (read). */
static PyramidAngles GetPyramidAngles(const float (&Angles)[2]) noexcept
{
    PyramidAngles Out;
    Out.m_Sines = Float4(sinf(Angles[0] * 0.5f), sinf(Angles[1] * 0.5f), 0.0f, 0.0f);
    Out.m_Cosines = Float4(cosf(Angles[0] * 0.5f), cosf(Angles[1] * 0.5f), 0.0f, 0.0f);
    Out.m_Tangents = Out.m_Sines / Out.m_Cosines; // z and w are 0 / 0, and not used

    // With s as the sum of the squared tangents: sqrt(s / (s + 1)).
    const Float4 Squares = Out.m_Tangents * Out.m_Tangents;
    const Float4 Sum = Float4::Splat(Squares.Splat<1>().GetX() + Squares.GetX());
    const Float4 Lengths = InverseSquareRoot(Sum + Float4(0.0f, 1.0f, 0.0f, 0.0f));
    const Float4 EdgeSine = Lengths.Splat<1>() / Lengths.Splat<0>();
    Out.m_Sines = (EdgeSine & LaneMask(false, false, false, true)) | Out.m_Sines;

    return Out;
}

/**
 * @brief The light as a camera: from the level's space to a clip space, as columns. A plane of the pyramid is the sum or the difference of
 * the last column and the first or second. The second half of 0x14077AB20 (read), which also works out the column for the depth; nothing
 * reads that one, so it is left out here, and with it the far plane.
 */
static Matrix4 GetPyramidColumns(const InputBoxSpotlight& Light, Float4 Tangents) noexcept
{
    const Float4 One = Float4::Splat(1.0f);
    const Float4 MaskW = LaneMask(false, false, false, true);
    const Float4 Right = KeepXyz(Float4::Load(Light.m_Right));
    const Float4 Up = KeepXyz(Float4::Load(Light.m_Up));
    const Float4 Forward = KeepXyz(Float4::Load(Light.m_Forward));

    // The axes as columns, and where the light stands, seen from itself.
    Matrix4 View = Matrix4{ { Right, Forward, Up, Float4::Zero() } }.GetTransposed();
    const Float4 Place = Select(MaskW, One, Float4::Load(Light.m_Position));
    View.m_Rows[3] = Float4::Zero() - Select(MaskW, Float4::Splat(-1.0f), View.Transform(Place));

    // From (right, forward, up) to (up, right, -forward).
    const Matrix4 Turn = { { Float4(0.0f, 1.0f, 0.0f, 0.0f), Float4(0.0f, 0.0f, -1.0f, 0.0f), Float4(1.0f, 0.0f, 0.0f, 0.0f),
                             Float4(0.0f, 0.0f, 0.0f, 1.0f) } };

    const float Size = Light.m_NearPlane + Light.m_NearPlane;
    const Float4 Sizes = Float4::Splat(Size) * Tangents;
    const Matrix4 Projection = { { Float4(Size / Sizes.GetX(), 0.0f, 0.0f, 0.0f), Float4(0.0f, Size / Sizes.Splat<1>().GetX(), 0.0f, 0.0f),
                                   Float4(0.0f, 0.0f, 0.0f, -1.0f), Float4::Zero() } };

    return (View * Turn * Projection).GetTransposed();
}

PreparedBoxSpotlight::PreparedBoxSpotlight(const InputBoxSpotlight& Light, const uint8_t* Visibility) noexcept
    : PreparedLight(Light), m_Visibility(Visibility)
{
    const Float4 Place = Float4::Load(Light.m_Position);
    const Float4 Range = Float4::Splat(Light.m_Range);
    const PyramidAngles Angles = GetPyramidAngles(Light.m_OuterAngles);

    m_Colour = Float4::Load(Light.m_Colour);
    m_Position = KeepXyz(Place);
    m_Forward = KeepXyz(Float4::Load(Light.m_Forward));
    m_Right = KeepXyz(Float4::Load(Light.m_Right));
    m_Up = KeepXyz(Float4::Load(Light.m_Up));
    m_FadeStart = Float4::Splat(Light.m_FadeStart);
    m_RangeSquared = GetSquare(Light.m_Range);
    m_FadeScale = GetFadeScale(Light.m_FadeStart, Light.m_Range);
    m_Falloff = GetFalloff(Light.m_FadeStart, Light.m_Range);
    m_OuterCosines = Angles.m_Cosines;
    m_MinusOuterSines = Float4::Zero() - Angles.m_Sines;

    const Matrix4 Columns = GetPyramidColumns(Light, Angles.m_Tangents);
    m_Planes[0] = Columns.m_Rows[3] + Columns.m_Rows[0];
    m_Planes[1] = Float4::Zero() - Columns.m_Rows[0] + Columns.m_Rows[3];
    m_Planes[2] = Float4::Zero() - Columns.m_Rows[1] + Columns.m_Rows[3];
    m_Planes[3] = Columns.m_Rows[1] + Columns.m_Rows[3];

    // The box around the light and the four corners at the pyramid's end.
    const Float4 Sizes = Angles.m_Tangents * Range;
    const Float4 ToRight = Sizes.Splat<1>() * Float4::Load(Light.m_Right);
    const Float4 ToUp = Sizes.Splat<0>() * Float4::Load(Light.m_Up);
    const Float4 ToEnd = Float4::Load(Light.m_Forward) * Range;
    const Float4 Reach = Absolute(ToUp) + Absolute(ToEnd) + Absolute(ToRight);
    const Float4 End = Place + ToEnd;
    const Float4 MinusUp = Float4::Zero() - ToUp;
    const Float4 Corners[4] = { ToRight + ToUp, MinusUp - ToRight, ToUp - ToRight, ToRight + MinusUp };
    const Float4 Highest = Max(Corners[0], Max(Corners[1], Max(Corners[2], Corners[3])));
    const Float4 Lowest = Min(Corners[0], Min(Corners[1], Min(Corners[2], Corners[3])));

    m_BoxMin = KeepXyz(Max(Place - Reach, Min(Place, Lowest + End)));
    m_BoxMax = Max(KeepXyz(Min(Reach + Place, Max(Place, Highest + End))), m_BoxMin);

    const Float4 Scale = ReciprocalEstimate(ConeTable::GetStep(m_OuterCosines));
    const Float4 InnerRight = Float4::Splat(cosf(Light.m_InnerAngles[0] * 0.5f));
    const Float4 InnerUp = Float4::Splat(cosf(Light.m_InnerAngles[1] * 0.5f));

    m_TableScale = Scale;
    m_TableOffset = Scale * (Float4::Zero() - m_OuterCosines) + Float4::Splat(1.0f);
    m_Cone.Fill(m_OuterCosines, Select(LaneMask(false, true, false, false), InnerUp, InnerRight));
}

} // namespace Enlighten
