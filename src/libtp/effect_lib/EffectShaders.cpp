#include "libtp/effect_lib/EffectShaders.h"

#include <d3dcompiler.h>
#include <wrl/client.h>

#include "capgras/Log.h"

namespace tp::effect_lib
{

/**
 * @brief Written after the code of retail's shaders 0, 2, 6 and 10; the names of the constants and textures are theirs. Retail has a vertex
 * and a geometry shader for each of them, which only leave out what the pixel shader does not ask for.
 */
static constexpr char kSource[] = R"hlsl(
cbuffer cbChangesEveryFrame : register(b0)
{
    row_major float4x4 Projection;
    float FogFar;
    float FogDistanceRev;
    float zAlphaDepth;
    float zAlphaRevStart;
    float zAlphaRevEnd;
    float screenSizeX;
    float screenSizeY;
    float screenStartOffsetX;
    float screenStartOffsetY;
    float zFar;
    float dynamicResolutionScaleX;
    float dynamicResolutionScaleY;
};

Texture2D texData0 : register(t0);
Texture2D texData1 : register(t1); // for what bends the picture its depth, as a part of zFar
Texture2D texData2 : register(t2); // for that the picture, for the others the depth
SamplerState texData0_s : register(s0);
SamplerState texData1_s : register(s1);
SamplerState texData2_s : register(s2);

struct SpriteCorner
{
    float3 Position : POSITION;
    float4 Color : COLOR;
    float2 Texture : TEXCOORD0;
    float3 Next : TEXCOORD1; // the next picture of the texture and its share
};

struct Corner
{
    float4 Position : SV_Position;
    float4 Color : COLOR;
    float2 Texture : TEXCOORD0;
    float4 Screen : TEXCOORD1; // x and y before the division, the depth as a part of zFar, w
    float3 Next : TEXCOORD2;
};

Corner VertexMain(SpriteCorner Source)
{
    static const float LeastInFog = 0.02;

    Corner Result;
    Result.Position = mul(Projection, float4(Source.Position, 1.0));
    Result.Color = Source.Color;
    Result.Color.a *= clamp((FogFar - Result.Position.w) * FogDistanceRev, LeastInFog, 1.0);
    Result.Texture = Source.Texture;
    Result.Screen = float4(Result.Position.xy, Result.Position.z / zFar, Result.Position.w);
    Result.Next = Source.Next;

    return Result;
}

[maxvertexcount(4)]
void GeometryMain(lineadj Corner Corners[4], inout TriangleStream<Corner> Strip)
{
    for (uint Index = 0; Index < 4; ++Index)
    {
        Strip.Append(Corners[Index]);
    }

    Strip.RestartStrip();
}

/** Where on the picture a point is, moved by Bend. */
float2 GetPlace(float4 Screen, float2 Bend)
{
    float2 Place = Screen.xy / Screen.w * float2(0.5, -0.5) + 0.5;
    Place = Place * float2(dynamicResolutionScaleX, dynamicResolutionScaleY) + Bend;

    return Place * float2(screenSizeX, screenSizeY) + float2(screenStartOffsetX, screenStartOffsetY);
}

float GetSoftness(float SceneDepth, float4 Screen)
{
    float Softness = saturate((SceneDepth - Screen.z) * zAlphaDepth);

    return Softness * Softness;
}

[earlydepthstencil]
float4 PlainMain(Corner Source) : SV_Target
{
    return texData0.Sample(texData0_s, Source.Texture) * Source.Color;
}

[earlydepthstencil]
float4 SoftMain(Corner Source) : SV_Target
{
    float4 Color = texData0.Sample(texData0_s, Source.Texture) * Source.Color;
    Color.a *= GetSoftness(texData2.Sample(texData2_s, GetPlace(Source.Screen, 0.0)).x, Source.Screen);

    return Color;
}

[earlydepthstencil]
float4 DistortionMain(Corner Source) : SV_Target
{
    static const float LargestBend = 0.07;

    float4 Bend = texData0.Sample(texData0_s, Source.Texture);
    float2 Place = GetPlace(Source.Screen, (Bend.xy - 0.5) * LargestBend);
    float Softness = GetSoftness(texData1.Sample(texData1_s, Place).x, Source.Screen);

    return float4(texData2.Sample(texData2_s, Place).rgb * Source.Color.rgb, Bend.a * Source.Color.a * Softness);
}

[earlydepthstencil]
float4 SoftBlendedMain(Corner Source) : SV_Target
{
    float4 Now = texData0.Sample(texData0_s, Source.Texture);
    float4 Next = texData0.Sample(texData0_s, Source.Next.xy);
    float4 Color = lerp(Now, Next, Source.Next.z) * Source.Color;
    Color.a *= GetSoftness(texData2.Sample(texData2_s, GetPlace(Source.Screen, 0.0)).x, Source.Screen);

    return Color;
}
)hlsl";

static rhi::RefPtr<rhi::Shader> Compile(rhi::Device& Device, rhi::StageMask Stage, const char* Entry, const char* Target)
{
    static constexpr UINT kFlags = D3DCOMPILE_OPTIMIZATION_LEVEL3 | D3DCOMPILE_WARNINGS_ARE_ERRORS;

    Microsoft::WRL::ComPtr<ID3DBlob> Bytecode;
    Microsoft::WRL::ComPtr<ID3DBlob> Errors;

    if (FAILED(D3DCompile(kSource, sizeof(kSource) - 1, "effect_sprites", nullptr, nullptr, Entry, Target, kFlags, 0, &Bytecode, &Errors)))
    {
        capgras::Log("effect_sprites, %s: %s", Entry, Errors ? static_cast<const char*>(Errors->GetBufferPointer()) : "not compiled");
        return {};
    }

    return Device.CreateShader(Stage, { static_cast<const uint8_t*>(Bytecode->GetBufferPointer()), Bytecode->GetBufferSize() });
}

EffectProgram BuildEffectProgram(rhi::Device& Device, EffectShader Shader)
{
    const char* PixelEntry = nullptr;

    switch (Shader)
    {
    case EffectShader::Plain:
        PixelEntry = "PlainMain";
        break;
    case EffectShader::Distortion:
        PixelEntry = "DistortionMain";
        break;
    case EffectShader::Soft:
        PixelEntry = "SoftMain";
        break;
    case EffectShader::SoftBlended:
        PixelEntry = "SoftBlendedMain";
        break;
    default:
        return {};
    }

    EffectProgram Program;
    Program.m_Vertex = Compile(Device, rhi::StageMask_Vertex, "VertexMain", "vs_5_0");
    Program.m_Geometry = Compile(Device, rhi::StageMask_Geometry, "GeometryMain", "gs_5_0");
    Program.m_Pixel = Compile(Device, rhi::StageMask_Pixel, PixelEntry, "ps_5_0");

    return Program;
}

} // namespace tp::effect_lib
