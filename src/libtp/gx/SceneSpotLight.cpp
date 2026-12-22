#include "libtp/gx/SceneSpotLight.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "libtp/rs/LightUnits.h"

namespace tp::gx
{

static constexpr float kLeastRange = 0.1f; // 0x140D4F044, which is the near plane of the map too

static float Dot(const K_MATH::CVector& Left, const K_MATH::CVector& Right) noexcept
{
    return Left.m_X * Right.m_X + Left.m_Y * Right.m_Y + Left.m_Z * Right.m_Z;
}

static K_MATH::CVector Cross(const K_MATH::CVector& Left, const K_MATH::CVector& Right) noexcept
{
    return { Left.m_Y * Right.m_Z - Left.m_Z * Right.m_Y, Left.m_Z * Right.m_X - Left.m_X * Right.m_Z,
             Left.m_X * Right.m_Y - Left.m_Y * Right.m_X };
}

static K_MATH::CVector Normalize(const K_MATH::CVector& Vector) noexcept
{
    return Vector * (1.0f / std::sqrt(Dot(Vector, Vector)));
}

/** @brief The shortest turn that brings the cone's axis, (0, -1, 0), to a direction. 0x1400FA680 (read). */
static K_MATH::CQuaternion TurnConeTo(const K_MATH::CVector& Direction) noexcept
{
    static constexpr K_MATH::CVector kAxis = { 0.0f, -1.0f, 0.0f };
    static constexpr float kNearlyOne = 0.99999f;

    const float Cosine = Dot(kAxis, Direction);

    if (std::abs(Cosine) > kNearlyOne)
    {
        // Straight up: half a turn about z, retail's cross product of the axis and x.
        return Cosine > 0.0f ? K_MATH::CQuaternion() : K_MATH::CQuaternion{ 0.0f, 0.0f, 1.0f, 0.0f };
    }

    const float Square = Cosine + Cosine + 2.0f; // of twice the cosine of half the angle
    const float Factor = 1.0f / std::sqrt(Square);
    const K_MATH::CVector Axis = Cross(kAxis, Direction) * Factor;

    return { Axis.m_X, Axis.m_Y, Axis.m_Z, Square * 0.5f * Factor };
}

K_MATH::CMatrix SceneSpotLight::MakeShadowMatrix(const SpotLightDescription& Description) noexcept
{
    static constexpr float kAlongUp = 0.99f; // 0x140AF4CC8
    static constexpr K_MATH::CVector kUp = { 0.0f, 0.0f, 1.0f };
    static constexpr K_MATH::CVector kOtherUp = { 0.0f, 1.0f, 0.0f };

    // Differs from retail on purpose: it takes the other one only along +z, and along -z divides by nothing.
    const K_MATH::CVector& Up = std::abs(Dot(Description.m_Direction, kUp)) > kAlongUp ? kOtherUp : kUp;
    const K_MATH::CVector Back = Normalize(Description.m_Direction * -1.0f);
    const K_MATH::CVector Side = Normalize(Cross(Up, Back));
    const K_MATH::CVector Above = Cross(Back, Side);
    const K_MATH::CVector* Axes[] = { &Side, &Above, &Back };

    K_MATH::CMatrix View;

    for (size_t Row = 0; Row < std::size(Axes); ++Row)
    {
        View.m_Rows[Row][0] = Axes[Row]->m_X;
        View.m_Rows[Row][1] = Axes[Row]->m_Y;
        View.m_Rows[Row][2] = Axes[Row]->m_Z;
        View.m_Rows[Row][K_MATH::kTranslationColumn] = -Dot(*Axes[Row], Description.m_Position);
    }

    const float Cotangent = 1.0f / std::tan(Description.m_OuterAngle * 0.5f);
    const float InverseDepth = 1.0f / (Description.m_Range - kLeastRange);

    K_MATH::CMatrix Projection;
    Projection.m_Rows[0][0] = Cotangent;
    Projection.m_Rows[1][1] = Cotangent;
    Projection.m_Rows[2][2] = InverseDepth * kLeastRange;
    Projection.m_Rows[2][3] = Description.m_Range * kLeastRange * InverseDepth;
    Projection.m_Rows[3][2] = -1.0f;
    Projection.m_Rows[3][3] = 0.0f;

    return Projection * View;
}

CbLightPosition SceneSpotLight::MakePositionConstants(const SpotLightDescription& Description) noexcept
{
    const K_MATH::CMatrix Place = K_MATH::MakeTransform(Description.m_Position, TurnConeTo(Description.m_Direction), 1.0f);
    const float InverseRange = 1.0f / std::max(Description.m_Range, kLeastRange);

    CbLightPosition Constants;
    std::copy_n(&Place.m_Rows[0][0], sizeof(Constants.m_LocalToWorld) / sizeof(float), &Constants.m_LocalToWorld[0][0]);
    Constants.m_PositionAndRadius[0] = Description.m_Position.m_X;
    Constants.m_PositionAndRadius[1] = Description.m_Position.m_Y;
    Constants.m_PositionAndRadius[2] = Description.m_Position.m_Z;
    Constants.m_PositionAndRadius[3] = Description.m_Range;
    Constants.m_Attenuation[0] = InverseRange;
    Constants.m_Attenuation[1] = InverseRange * InverseRange;
    Constants.m_Attenuation[2] = 1.0f;

    return Constants;
}

CbSpotLight SceneSpotLight::MakeConeConstants(const SpotLightDescription& Description) noexcept
{
    CbSpotLight Constants;
    Constants.m_Direction[0] = Description.m_Direction.m_X;
    Constants.m_Direction[1] = Description.m_Direction.m_Y;
    Constants.m_Direction[2] = Description.m_Direction.m_Z;
    Constants.m_CosineOuter = std::cos(Description.m_OuterAngle * 0.5f);
    Constants.m_InverseCosineRange = 1.0f / (std::cos(Description.m_InnerAngle * 0.5f) - Constants.m_CosineOuter);
    Constants.m_TangentOuter = std::tan(Description.m_OuterAngle * 0.5f);

    return Constants;
}

/** @brief In 0x14084FBE0 (read). */
void SceneSpotLight::WriteConstants(void) noexcept
{
    CbLightColor Color;
    std::transform(std::begin(m_Description.m_Color), std::end(m_Description.m_Color), Color.m_Color,
                   [this](float Channel) { return rs::ToLinear(Channel) * m_Description.m_Intensity; });

    CbSpotLightShadow Shadow;
    Shadow.m_WorldToMap = MakeShadowMatrix(m_Description);
    Shadow.m_Direction[0] = m_Description.m_Direction.m_X;
    Shadow.m_Direction[1] = m_Description.m_Direction.m_Y;
    Shadow.m_Direction[2] = m_Description.m_Direction.m_Z;
    Shadow.m_NormalOffsetScale = m_Description.m_NormalOffsetScale;
    Shadow.m_SlopeScaleBias = m_Description.m_SlopeScaleBias;
    Shadow.m_ConstantBias = m_Description.m_ConstantBias;
    Shadow.m_CameraBias = m_Description.m_CameraBias;

    m_Position = m_PositionBuffer.Write(m_Version, MakePositionConstants(m_Description));
    m_Color = m_ColorBuffer.Write(m_Version, Color);
    m_Cone = m_ConeBuffer.Write(m_Version, MakeConeConstants(m_Description));
    m_Shadow = m_ShadowBuffer.Write(m_Version, Shadow);
    m_Version = (m_Version + 1) % PassConstants<CbSpotLight>::kFramesInFlight;
}

void SceneSpotLight::Update(const SpotLightDescription& Description) noexcept
{
    if (Description == m_Description)
    {
        return;
    }

    const uint32_t MapSize = m_Description.m_MapSize;
    m_Description = Description;
    m_Description.m_MapSize = MapSize;
    WriteConstants();
}

bool SceneSpotLight::Initialize(rhi::Device& Device, const SpotLightDescription& Description)
{
    static constexpr auto kFormat = static_cast<rhi::Format>(51); // 0x14084FBE0 (read), as the sun's

    m_Description = Description;

    rhi::TextureDesc Desc;
    Desc.m_Flags = rhi::TextureFlag_ShaderResource | rhi::TextureFlag_DepthStencil;
    Desc.m_Width = Description.m_MapSize;
    Desc.m_Height = Description.m_MapSize;
    Desc.m_Format = kFormat;
    const rhi::RefPtr<rhi::Texture> Map = Device.CreateTexture("SpotLightShadowMap", Desc);

    if (!Map || !m_PositionBuffer.Initialize(Device) || !m_ColorBuffer.Initialize(Device) || !m_ConeBuffer.Initialize(Device) ||
        !m_ShadowBuffer.Initialize(Device))
    {
        return false;
    }

    WriteConstants();
    m_Map = Device.CreateTextureView(*Map);
    m_MapTarget = rhi::RefPtr<rhi::DrawLump>::Adopt(new rhi::DrawLump({}, Device.CreateDepthStencilView(*Map)));

    return static_cast<bool>(m_Map);
}

bool SceneSpotLight::CanReach(const K_MATH::BoundingBox& Box) const noexcept
{
    // Retail takes the whole angle here, not half of it, so it keeps more than it has to.
    const float Cosine = std::cos(m_Description.m_OuterAngle);
    const float Sine = std::sin(m_Description.m_OuterAngle);
    const K_MATH::CVector HalfSize = (Box.m_Max - Box.m_Min) * 0.5f;
    const K_MATH::CVector Offset = (Box.m_Min + Box.m_Max) * 0.5f - m_Description.m_Position;
    const float Radius = Dot(HalfSize, HalfSize); // squared, as is the distance
    const float Distance = Dot(Offset, Offset);
    const float Along = Dot(Offset, m_Description.m_Direction);

    if (Radius >= Distance || (Along > 0.0f && Along * Along >= Cosine * Cosine * Distance))
    {
        return true;
    }

    // Along the nearest line of the cone; what is left of the distance is the way to that line.
    const float AlongSide = std::sqrt(std::max(0.0f, Distance - Along * Along)) * Sine + Along * Cosine;

    return AlongSide >= 0.0f && AlongSide * AlongSide - Distance + Radius >= 0.0f;
}

} // namespace tp::gx
