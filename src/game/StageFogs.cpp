#include "game/StageFogs.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>

static float Mix(float From, float To, float Share) noexcept
{
    return Share >= 1.0f ? To : From + (To - From) * Share;
}

template <size_t Count>
static void Mix(float (&Target)[Count], const float (&From)[Count], const float (&To)[Count], float Share) noexcept
{
    std::transform(std::begin(From), std::end(From), std::begin(To), Target, [Share](float A, float B) { return Mix(A, B, Share); });
}

const char* StageFogs::CubemapFog::GetPackNameInFile(void) const noexcept
{
    static_assert(sizeof(tp::xon::hash_utf8_ptr) == sizeof(m_PackName));

    return reinterpret_cast<const tp::xon::hash_utf8_ptr*>(m_PackName)->m_Text.Get();
}

StageFogs BlendFogs(const StageFogs& From, const StageFogs& To, float Share) noexcept
{
    StageFogs Result = To; // the switches and the texture

    Mix(Result.m_Fog.m_Color, From.m_Fog.m_Color, To.m_Fog.m_Color, Share);
    Result.m_Fog.m_StartDistance = Mix(From.m_Fog.m_StartDistance, To.m_Fog.m_StartDistance, Share);
    Result.m_Fog.m_EndDistance = Mix(From.m_Fog.m_EndDistance, To.m_Fog.m_EndDistance, Share);
    Result.m_Fog.m_ClipDistance = Mix(From.m_Fog.m_ClipDistance, To.m_Fog.m_ClipDistance, Share);
    Result.m_Fog.m_Density = Mix(From.m_Fog.m_Density, To.m_Fog.m_Density, Share);

    for (size_t Index = 0; Index < std::size(Result.m_HeightLayers); ++Index)
    {
        const StageFogs::HeightLayer& LayerFrom = From.m_HeightLayers[Index];
        const StageFogs::HeightLayer& LayerTo = To.m_HeightLayers[Index];
        StageFogs::HeightLayer& Layer = Result.m_HeightLayers[Index];
        Mix(Layer.m_Color, LayerFrom.m_Color, LayerTo.m_Color, Share);
        Layer.m_Height = Mix(LayerFrom.m_Height, LayerTo.m_Height, Share);
        Layer.m_HeightFalloff = Mix(LayerFrom.m_HeightFalloff, LayerTo.m_HeightFalloff, Share);
        Layer.m_Density = Mix(LayerFrom.m_Density, LayerTo.m_Density, Share);
        Layer.m_StartDistance = Mix(LayerFrom.m_StartDistance, LayerTo.m_StartDistance, Share);
        Layer.m_CutoffDistance = Mix(LayerFrom.m_CutoffDistance, LayerTo.m_CutoffDistance, Share);
        Layer.m_MaxOpacity = Mix(LayerFrom.m_MaxOpacity, LayerTo.m_MaxOpacity, Share);
    }

    const tp::gx::VolumeFogSetting& VolumeFrom = From.m_VolumeFog;
    const tp::gx::VolumeFogSetting& VolumeTo = To.m_VolumeFog;
    Mix(Result.m_VolumeFog.m_Color, VolumeFrom.m_Color, VolumeTo.m_Color, Share);
    Result.m_VolumeFog.m_Range = Mix(VolumeFrom.m_Range, VolumeTo.m_Range, Share);
    Result.m_VolumeFog.m_Anisotropy = Mix(VolumeFrom.m_Anisotropy, VolumeTo.m_Anisotropy, Share);
    Result.m_VolumeFog.m_Scattering = Mix(VolumeFrom.m_Scattering, VolumeTo.m_Scattering, Share);
    Result.m_VolumeFog.m_Sharpness = Mix(VolumeFrom.m_Sharpness, VolumeTo.m_Sharpness, Share);

    const StageFogs::SkyTextureFog& SkyFrom = From.m_SkyTextureFog;
    const StageFogs::SkyTextureFog& SkyTo = To.m_SkyTextureFog;
    Result.m_SkyTextureFog.m_StartDistance = Mix(SkyFrom.m_StartDistance, SkyTo.m_StartDistance, Share);
    Result.m_SkyTextureFog.m_EndDistance = Mix(SkyFrom.m_EndDistance, SkyTo.m_EndDistance, Share);
    Result.m_SkyTextureFog.m_ClipDistance = Mix(SkyFrom.m_ClipDistance, SkyTo.m_ClipDistance, Share);
    Result.m_SkyTextureFog.m_Density = Mix(SkyFrom.m_Density, SkyTo.m_Density, Share);

    const StageFogs::CubemapFog& CubeFrom = From.m_CubemapFog;
    const StageFogs::CubemapFog& CubeTo = To.m_CubemapFog;
    Result.m_CubemapFog.m_StartDistance = Mix(CubeFrom.m_StartDistance, CubeTo.m_StartDistance, Share);
    Result.m_CubemapFog.m_EndDistance = Mix(CubeFrom.m_EndDistance, CubeTo.m_EndDistance, Share);
    Result.m_CubemapFog.m_LightFalloff = Mix(CubeFrom.m_LightFalloff, CubeTo.m_LightFalloff, Share);
    Mix(Result.m_CubemapFog.m_Angles, CubeFrom.m_Angles, CubeTo.m_Angles, Share);
    Result.m_CubemapFog.m_Density = Mix(CubeFrom.m_Density, CubeTo.m_Density, Share);

    return Result;
}

/** @brief About y, then x, then z. 0x140072280 (read). */
static tp::K_MATH::CQuaternion MakeTurn(const float (&Degrees)[3]) noexcept
{
    static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;

    using tp::K_MATH::MakeRotation;

    return MakeRotation({ 0.0f, 0.0f, Degrees[2] * kRadiansPerDegree }) * MakeRotation({ Degrees[0] * kRadiansPerDegree, 0.0f, 0.0f }) *
           MakeRotation({ 0.0f, Degrees[1] * kRadiansPerDegree, 0.0f });
}

tp::gx::SceneFogs MakeSceneFogs(const StageFogs& Settings) noexcept
{
    static constexpr float kColorSteps = 255.0f; // retail keeps this one colour in eight bits a channel (0x1403635DA, read)

    tp::gx::SceneFogs Result;

    tp::gx::SceneFog& Fog = Result.m_Fog;
    Fog.m_bIsVisible = true;
    Fog.m_Mode = Settings.m_Fog.m_Mode;
    std::transform(std::begin(Settings.m_Fog.m_Color), std::end(Settings.m_Fog.m_Color), std::begin(Fog.m_Color),
                   [](float Channel) { return std::clamp(std::trunc(Channel * kColorSteps) / kColorSteps, 0.0f, 1.0f); });
    Fog.m_StartDistance = Settings.m_Fog.m_StartDistance;
    Fog.m_EndDistance = std::max(Settings.m_Fog.m_StartDistance, Settings.m_Fog.m_EndDistance);
    Fog.m_ClipDistance = Settings.m_Fog.m_ClipDistance;
    Fog.m_Density = Settings.m_Fog.m_Density;

    Result.m_HeightFog.m_bIsVisible = true;

    for (size_t Index = 0; Index < std::size(Settings.m_HeightLayers); ++Index)
    {
        const StageFogs::HeightLayer& Source = Settings.m_HeightLayers[Index];
        tp::gx::SceneHeightFog::Layer& Layer = Result.m_HeightFog.m_Layers[Index];
        Layer.m_bIsVisible = Settings.m_bHeightLayers[Index] != 0;
        std::transform(std::begin(Source.m_Color), std::end(Source.m_Color), std::begin(Layer.m_Color),
                       [](float Channel) { return std::clamp(Channel, 0.0f, 1.0f); });
        Layer.m_Density = Source.m_Density;
        Layer.m_Height = Source.m_Height;
        Layer.m_HeightFalloff = Source.m_HeightFalloff;
        Layer.m_StartDistance = Source.m_StartDistance;
        Layer.m_CutoffDistance = Source.m_CutoffDistance;
        Layer.m_MaxOpacity = Source.m_MaxOpacity;
    }

    tp::gx::SceneSkyTextureFog& SkyFog = Result.m_SkyTextureFog;
    SkyFog.m_bIsVisible = Settings.m_SkyTextureFog.m_bEnabled != 0;
    SkyFog.m_Mode = Settings.m_SkyTextureFog.m_Mode;
    SkyFog.m_StartDistance = Settings.m_SkyTextureFog.m_StartDistance;
    SkyFog.m_EndDistance = Settings.m_SkyTextureFog.m_EndDistance;
    SkyFog.m_ClipDistance = Settings.m_SkyTextureFog.m_ClipDistance;
    SkyFog.m_Density = Settings.m_SkyTextureFog.m_Density;

    tp::gx::SceneCubemapFog& CubeFog = Result.m_CubemapFog;
    CubeFog.m_bIsVisible = Settings.m_CubemapFog.m_bEnabled != 0;
    CubeFog.m_Mode = Settings.m_CubemapFog.m_Mode;
    CubeFog.m_StartDistance = Settings.m_CubemapFog.m_StartDistance;
    CubeFog.m_EndDistance = Settings.m_CubemapFog.m_EndDistance;
    CubeFog.m_Density = Settings.m_CubemapFog.m_Density;
    CubeFog.m_LightFalloff = Settings.m_CubemapFog.m_LightFalloff;
    CubeFog.m_Rotation = MakeTurn(Settings.m_CubemapFog.m_Angles);
    Result.m_VolumeFog = Settings.m_VolumeFog;

    return Result;
}
