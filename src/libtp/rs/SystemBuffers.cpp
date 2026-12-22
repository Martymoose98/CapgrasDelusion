#include "libtp/rs/SystemBuffers.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <numbers>

#include "libtp/gx/Exposure.h"

namespace tp::rs
{

static constexpr float kColorGamma = 2.2f;
static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;
static constexpr size_t kColorChannels = 3;
static constexpr int kAxes = 3;

static float Clamp01(float Value) noexcept
{
    return std::clamp(Value, 0.0f, 1.0f);
}

static K_MATH::CVector Normalize(const K_MATH::CVector& Vector) noexcept
{
    return Vector * (1.0f / std::sqrt(Vector.m_X * Vector.m_X + Vector.m_Y * Vector.m_Y + Vector.m_Z * Vector.m_Z));
}

static void Store(const K_MATH::CVector& Source, float (&Target)[3]) noexcept
{
    Target[0] = Source.m_X;
    Target[1] = Source.m_Y;
    Target[2] = Source.m_Z;
}

static Float3Padded Pad(const K_MATH::CVector& Source) noexcept
{
    return { Source.m_X, Source.m_Y, Source.m_Z, 0.0f };
}

/** @brief The way the light goes that comes from the z axis, turned about x and then about y. 0x1400E1F30 with 0x140894450 (read). */
static K_MATH::CVector MakeLightDirection(float AngleX, float AngleY) noexcept
{
    const float X = AngleX * kRadiansPerDegree;
    const float Y = AngleY * kRadiansPerDegree;

    // Retail multiplies by the turned matrix from the other side, so that the angles count the other way round.
    return { std::sin(Y), -std::cos(Y) * std::sin(X), -std::cos(Y) * std::cos(X) };
}

Matrix3x4::Matrix3x4(const K_MATH::CMatrix& Source) noexcept
{
    memcpy(m_Rows, Source.m_Rows, sizeof(m_Rows));
}

void SystemCbScene::SetCamera(const K_MATH::CMatrix& View, const K_MATH::CMatrix& Projection, float Near, float Far, bool IsFirst) noexcept
{
    const auto KeepLast = [this](void)
    {
        m_PreviousView = m_View;
        m_PreviousProjection = m_Projection;
        m_PreviousViewProjection = m_ViewProjection;
        m_PreviousInverseView = m_InverseView;
        m_PreviousInverseProjection = m_InverseProjection;
        m_PreviousInverseViewProjection = m_InverseViewProjection;
    };

    if (!IsFirst)
    {
        KeepLast();
    }

    const K_MATH::CMatrix InverseView = K_MATH::Inverse(View);

    m_View = Matrix3x4(View);
    m_Projection = Projection;
    m_ViewProjection = Projection * View;
    m_InverseView = Matrix3x4(InverseView);
    m_InverseProjection = K_MATH::InverseProjection(Projection);
    m_InverseViewProjection = InverseView * m_InverseProjection;

    if (IsFirst)
    {
        KeepLast();
    }

    const float ToRight = Projection.m_Rows[0][0];
    const float ToTop = Projection.m_Rows[1][1];

    m_UvToView[1] = Far / ToTop;
    m_UvToView[0] = m_UvToView[1] * ToTop / ToRight;
    m_FrustumCorner[0] = m_UvToView[0];
    m_FrustumCorner[1] = m_UvToView[1];
    m_FrustumCorner[2] = Far;
    m_NearClip = Near;
    m_FarClip = Far;
    m_CameraFov = 2.0f * std::atan(1.0f / ToTop);

    // The rows of the view are the camera's axes.
    const auto GetRow = [&View](int Row) -> K_MATH::CVector { return { View.m_Rows[Row][0], View.m_Rows[Row][1], View.m_Rows[Row][2] }; };

    const K_MATH::CVector Up = Normalize(GetRow(1));
    const K_MATH::CVector Backward = GetRow(2);

    Store(InverseView.GetColumn(K_MATH::kTranslationColumn), m_CameraPosition);
    Store(Backward, m_CameraDirection);
    Store(Up, m_CameraUp);
    Store(Normalize(GetRow(0)), m_CameraSide);
    Store(Normalize(Normalize(Backward) + Up) * -1.0f, m_IrisCausticsLightDirection);
}

void SystemCbScene::SetCharacterLight(const CharacterLight& Light) noexcept
{
    m_EyeLightScale = Light.m_EyeLightScale;
    std::copy(std::begin(Light.m_EyeLightFadeDistance), std::end(Light.m_EyeLightFadeDistance), m_EyeLightFadeDistance);
    m_EyeEmissiveCubeScale = Light.m_EyeEmissiveCubeScale;
    m_EyeSpecularityScale = Light.m_EyeSpecularityScale;
    m_EyeFixedLightOffsetDirection[0] = Light.m_EyeFixedLightOffset[0];
    m_EyeFixedLightOffsetDirection[1] = Light.m_EyeFixedLightOffset[1];
    m_EyeFixedLightOffsetDirection[2] = 0.0f;
    m_EyeFixedLightOffsetDirection[3] = Light.m_bEyeFixedLight != 0 ? 1.0f : 0.0f;
}

CbDynamicResolution CbDynamicResolution::Make(uint32_t Width, uint32_t Height, float Scale) noexcept
{
    const float WholeWidth = static_cast<float>(Width);
    const float WholeHeight = static_cast<float>(Height);

    CbDynamicResolution Result;
    Result.m_StaticSize[0] = WholeWidth;
    Result.m_StaticSize[1] = WholeHeight;
    Result.m_DynamicSize[0] = std::floor(WholeWidth * std::min(Scale, 1.0f));
    Result.m_DynamicSize[1] = std::floor(WholeHeight * std::min(Scale, 1.0f));
    Result.m_DownScale[0] = Result.m_DynamicSize[0] / WholeWidth;
    Result.m_DownScale[1] = Result.m_DynamicSize[1] / WholeHeight;
    Result.m_UpScale[0] = 1.0f / Result.m_DownScale[0];
    Result.m_UpScale[1] = Result.m_UpScale[0];

    return Result;
}

float SkyAdaptation::Update(const gx::SceneSkyLight* Sky, float MeasuredEv, float DeltaSeconds, bool IsCut) noexcept
{
    static constexpr float kStepsPerSecond = 2.0f; // 0x14130E500

    if (Sky == nullptr || !Sky->m_bHasReferenceEv)
    {
        m_ReferenceEv = MeasuredEv;
        m_Ev = MeasuredEv;
    }
    else if (m_ReferenceEv != Sky->m_ReferenceEv)
    {
        m_ReferenceEv = Sky->m_ReferenceEv;
        m_Ev = MeasuredEv;
    }
    else
    {
        const float Kept = IsCut ? 0.0f : Clamp01(1.0f - DeltaSeconds * kStepsPerSecond);
        m_Ev = (1.0f - Kept) * MeasuredEv + Kept * m_Ev;
    }

    return std::pow(2.0f, m_Ev - m_ReferenceEv);
}

SystemCbLight MakeLightConstants(const gx::SceneDirectionalLight* Sun, const gx::SceneSkyLight* Sky, float Ev, float SkyFactor) noexcept
{
    const float Exposure = gx::GetExposureNormalizeFactor(Ev);
    SystemCbLight Result;

    if (Sun != nullptr)
    {
        for (size_t Channel = 0; Channel < kColorChannels; ++Channel)
        {
            Result.m_DirectionalLightColor[Channel] = std::pow(Clamp01(Sun->m_Color[Channel]), kColorGamma);
        }

        Result.m_DirectionalLightColor[3] = Exposure * Sun->m_Illuminance;
        Result.m_DirectionalLightDirection = Pad(Sun->m_Direction);
    }

    if (Sky != nullptr)
    {
        for (size_t Channel = 0; Channel < kColorChannels; ++Channel)
        {
            Result.m_SkyLightDiffuseIntensity[Channel] = Sky->m_DiffuseColor[Channel] * Sky->m_DiffuseIntensity * Exposure;
            Result.m_SkyLightSpecularIntensity[Channel] = Sky->m_SpecularColor[Channel] * Sky->m_SpecularIntensity * SkyFactor * Exposure;
        }

        Result.m_SkyLightSpecularIntensity[3] = gx::GetExposureNormalizeFactor(Sky->m_TextureEv);
        std::transform(std::begin(Sky->m_Harmonics), std::end(Sky->m_Harmonics), Result.m_Harmonics, Pad);

        const K_MATH::CMatrix Rotation = K_MATH::MakeTransform({}, Sky->m_Rotation, 1.0f);

        for (int Row = 0; Row < kAxes; ++Row)
        {
            for (int Column = 0; Column < kAxes; ++Column)
            {
                Result.m_IblInverseRotation.m_Rows[Row][Column] = Rotation.m_Rows[Column][Row];
            }
        }
    }

    return Result;
}

SystemCbLocalIbl MakeLocalIblConstants(const gx::SceneLocalSkyLight* Light, float Ev) noexcept
{
    SystemCbLocalIbl Result;

    if (Light == nullptr)
    {
        return Result;
    }

    const float Exposure = gx::GetExposureNormalizeFactor(Ev);
    const Matrix3x4 Inverse(K_MATH::Inverse(K_MATH::MakeTransform(Light->m_BoxPosition, Light->m_BoxRotation, 1.0f)));

    memcpy(Result.m_BoxTransformInverse, Inverse.m_Rows, sizeof(Result.m_BoxTransformInverse));
    Store(Light->m_BoxHalfSize, Result.m_BoxHalfExtent);
    Result.m_bParallaxCorrect = Light->m_bCorrectsParallax ? 1 : 0;
    Result.m_CameraOffset = Pad(Light->m_CaptureOffset);
    Result.m_Count = 1;

    for (size_t Channel = 0; Channel < kColorChannels; ++Channel)
    {
        Result.m_Intensity[Channel] = Light->m_Color[Channel] * Light->m_Intensity * Exposure;
    }

    return Result;
}

SystemCbRimLight MakeRimLightConstants(const CharacterLight& Light) noexcept
{
    // The first four functions on a sphere, for light that is spread by the cosine. 0x1408941F0 (read), which turns z round, and only z.
    static constexpr float kSpread = 4.1887903f;        // 4 / 3 of pi
    static constexpr float kConstantTerm = 0.28209481f; // half the root of 1 / pi
    static constexpr float kLinearTerm = 0.48860252f;   // half the root of 3 / pi

    const K_MATH::CVector Reflector = MakeLightDirection(Light.m_ReflectorAngleX, Light.m_ReflectorAngleY);
    const float Terms[] = { kConstantTerm, Reflector.m_Y * kLinearTerm, Reflector.m_Z * -kLinearTerm, Reflector.m_X * kLinearTerm };

    SystemCbRimLight Result;
    Result.m_RimLightPower = Light.m_RimPower;
    Result.m_RimLightDirection = Pad(MakeLightDirection(Light.m_RimAngleX, Light.m_RimAngleY));

    // Neither of the two is multiplied by the exposure.
    for (size_t Channel = 0; Channel < kColorChannels; ++Channel)
    {
        Result.m_RimLightColor[Channel] = Clamp01(Light.m_RimColor[Channel]) * Light.m_RimIntensity;

        const float Reflected = Clamp01(Light.m_ReflectorColor[Channel]) * Light.m_ReflectorIntensity * kSpread;

        for (size_t Term = 0; Term < std::size(Terms); ++Term)
        {
            Result.m_ReflectorHarmonics[Term][Channel] = Reflected * Terms[Term];
        }
    }

    for (float (&Row)[4] : Result.m_ReflectorHarmonics)
    {
        Row[3] = 1.0f;
    }

    return Result;
}

} // namespace tp::rs
