#include "libtp/rs/FogConstants.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "libtp/rs/LightUnits.h"

namespace tp::rs
{

bool FogBuffers::Initialize(rhi::Device& Device)
{
    static constexpr auto kFormat = static_cast<rhi::Format>(28); // R8G8B8A8_UNORM (ours)

    rhi::TextureDesc Desc;
    Desc.m_Type = rhi::TextureType::Cube;
    Desc.m_Format = kFormat;
    const rhi::RefPtr<rhi::Texture> NoCubemap = Device.CreateTexture("dummy_cubemap", Desc);

    if (!NoCubemap)
    {
        return false;
    }

    m_NoCubemap = Device.CreateTextureView(*NoCubemap);

    return m_NoCubemap && m_Branch.Initialize(Device) && m_NoFogsBranch.Initialize(Device) && m_Fog.Initialize(Device) &&
           m_HeightFog.Initialize(Device) && m_SkyTextureFog.Initialize(Device) && m_CubemapFog.Initialize(Device);
}

SystemCbFogsBranch FogBuffers::MakeBranch(const gx::SceneFogs& Fogs) noexcept
{
    static constexpr float kSkyTextureDownScale = 4.0f;

    SystemCbFogsBranch Result;

    if (Fogs.m_Fog.m_bIsVisible)
    {
        Result.m_FogEnabled = 1;
        Result.m_FogMode = static_cast<int32_t>(Fogs.m_Fog.m_Mode);
    }

    Result.m_HeightFogEnabled = Fogs.m_HeightFog.m_bIsVisible ? 1 : 0;

    if (Fogs.m_SkyTextureFog.m_bIsVisible)
    {
        Result.m_SkyTextureFogEnabled = 1;
        Result.m_SkyTextureFogMode = static_cast<int32_t>(Fogs.m_SkyTextureFog.m_Mode);
        Result.m_SkyTextureDownScale = kSkyTextureDownScale;
    }

    if (Fogs.m_CubemapFog.m_bIsVisible)
    {
        Result.m_CubemapFogEnabled = 1;
        Result.m_CubemapFogMode = static_cast<int32_t>(Fogs.m_CubemapFog.m_Mode);
    }

    return Result;
}

SystemCbFog FogBuffers::MakeFog(const gx::SceneFog& Fog, float FarClip) noexcept
{
    static constexpr float kShortestWay = 0.01f;

    SystemCbFog Result;
    std::copy(std::begin(Fog.m_Color), std::end(Fog.m_Color), Result.m_Color);
    Result.m_StartDistance = Fog.m_StartDistance;
    Result.m_EndDistance = std::max(Fog.m_EndDistance, Fog.m_StartDistance + kShortestWay);
    Result.m_ClipDistance = Fog.m_ClipDistance >= 0.0f ? Fog.m_ClipDistance : FarClip;
    Result.m_Density = Fog.m_Density;

    return Result;
}

SystemCbHeightFog FogBuffers::MakeHeightFog(const gx::SceneHeightFog& Fog) noexcept
{
    static constexpr float kMetresPerKilometre = 1000.0f;

    SystemCbHeightFog Result;

    for (uint32_t Index = 0; Index < SystemCbHeightFog::kLayerCount; ++Index)
    {
        const gx::SceneHeightFog::Layer& Layer = Fog.m_Layers[Index];
        SystemCbHeightFog::Color& Color = Result.m_InscatteringColors[Index];
        std::transform(std::begin(Color.m_Color), std::end(Color.m_Color), std::begin(Layer.m_Color), std::begin(Color.m_Color),
                       [](float, float Channel) { return ToLinear(Channel); });
        Color.m_LeastTransmittance = 1.0f - std::clamp(Layer.m_MaxOpacity, 0.0f, 1.0f);

        Result.m_Params0[Index].m_HeightFalloff = Layer.m_HeightFalloff / kMetresPerKilometre;
        Result.m_Params0[Index].m_StartDistance = Layer.m_StartDistance;
        Result.m_Params1[Index].m_Density = Layer.m_Density / kMetresPerKilometre;
        Result.m_Params1[Index].m_Height = Layer.m_Height;
        Result.m_Params1[Index].m_CutoffDistance = Layer.m_CutoffDistance;
        Result.m_Calculable[Index] = Layer.m_bIsVisible ? 1 : 0;
    }

    Result.m_AlgorithmMix = Fog.m_bMixesAlgorithms ? 1 : 0;

    return Result;
}

SystemCbSkyTextureFog FogBuffers::MakeSkyTextureFog(const gx::SceneSkyTextureFog& Fog) noexcept
{
    return { Fog.m_StartDistance, Fog.m_EndDistance, Fog.m_ClipDistance, Fog.m_Density };
}

SystemCbCubemapFog FogBuffers::MakeCubemapFog(const gx::SceneCubemapFog& Fog) noexcept
{
    const K_MATH::CVector& Light = Fog.m_LightDirection;
    const float Length = std::sqrt(Light.m_X * Light.m_X + Light.m_Y * Light.m_Y + Light.m_Z * Light.m_Z);

    // The columns of the turn are its axes; as rows they turn a direction of the world back.
    const K_MATH::CVector Axes[] = { K_MATH::Rotate(Fog.m_Rotation, { 1.0f, 0.0f, 0.0f }),
                                     K_MATH::Rotate(Fog.m_Rotation, { 0.0f, 1.0f, 0.0f }),
                                     K_MATH::Rotate(Fog.m_Rotation, { 0.0f, 0.0f, 1.0f }) };

    SystemCbCubemapFog Result;

    if (Length > 0.0f)
    {
        Result.m_LightDirection[0] = Light.m_X / Length;
        Result.m_LightDirection[1] = Light.m_Y / Length;
        Result.m_LightDirection[2] = Light.m_Z / Length;
    }

    for (size_t Row = 0; Row < std::size(Axes); ++Row)
    {
        Result.m_Rotation.m_Rows[Row][0] = Axes[Row].m_X;
        Result.m_Rotation.m_Rows[Row][1] = Axes[Row].m_Y;
        Result.m_Rotation.m_Rows[Row][2] = Axes[Row].m_Z;
    }

    Result.m_LightFalloff = Fog.m_LightFalloff;
    Result.m_StartDistance = Fog.m_StartDistance;
    Result.m_EndDistance = Fog.m_EndDistance;
    Result.m_Density = Fog.m_Density;

    return Result;
}

void FogBuffers::Update(const gx::SceneFogs& Fogs, float FarClip, uint32_t FrameSlot)
{
    const bool HasCubemap = Fogs.m_CubemapFog.m_bIsVisible && Fogs.m_CubemapFog.m_Texture;

    m_Constants.m_Branch = m_Branch.Write(FrameSlot, MakeBranch(Fogs));
    m_Constants.m_NoFogsBranch = m_NoFogsBranch.Write(FrameSlot, {});
    m_Constants.m_Fog = m_Fog.Write(FrameSlot, Fogs.m_Fog.m_bIsVisible ? MakeFog(Fogs.m_Fog, FarClip) : SystemCbFog());
    m_Constants.m_HeightFog =
        m_HeightFog.Write(FrameSlot, Fogs.m_HeightFog.m_bIsVisible ? MakeHeightFog(Fogs.m_HeightFog) : SystemCbHeightFog());
    m_Constants.m_SkyTextureFog = m_SkyTextureFog.Write(
        FrameSlot, Fogs.m_SkyTextureFog.m_bIsVisible ? MakeSkyTextureFog(Fogs.m_SkyTextureFog) : SystemCbSkyTextureFog());
    m_Constants.m_CubemapFog =
        m_CubemapFog.Write(FrameSlot, Fogs.m_CubemapFog.m_bIsVisible ? MakeCubemapFog(Fogs.m_CubemapFog) : SystemCbCubemapFog());
    m_Constants.m_Cubemap = HasCubemap ? Fogs.m_CubemapFog.m_Texture : m_NoCubemap;
}

} // namespace tp::rs
