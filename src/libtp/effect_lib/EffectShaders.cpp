#include "libtp/effect_lib/EffectShaders.h"

#include <d3dcompiler.h>
#include <string>
#include <wrl/client.h>

#include "capgras/Log.h"
#include "libtp/effect_lib/EffectSolidShaders.h"

namespace tp::effect_lib
{

/**
 * @brief Written after the code of retail's shaders 0, 2, 4, 6 and 10; the names of the constants and textures are theirs. Retail has a
 * vertex and a geometry shader for each of them, which for all but the lit one only leave out what the pixel shader does not ask for.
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
    float3 Detail : TEXCOORD1; // the next picture of the texture and its share, or the normal
    float4 Middle : TEXCOORD2; // of the sprite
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
    Result.Next = Source.Detail;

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

/** @brief What the lit sprites have on top of that: retail's shader 4. */
static constexpr char kLitSource[] = R"hlsl(
cbuffer CbShadow : register(b1)
{
    int split_count;
    float constant_bias;
    float slope_scale_bias;
    float normal_offset_scale;
    float4 split_position;
    float3 shadow_color;
    float2 shadow_limit;
    float2 shadow_map_size;
    row_major float4x4 mtx_shadow[4];
    float4 cascade_blend_band_far_range;
    float4 camera_bias;
    float3 camera_dir;
    float constant_bias1;
    float constant_bias2;
    float constant_bias3;
};

cbuffer SystemCbScene : register(b4)
{
    row_major float3x4 gMtxView;
    float4 SceneUnread[41];
    float2 gUVToView;
    float gNearClip;
    float gFarClip;
    float3 gCameraPos;
    float gCameraFov;
    float4 SceneUnread1;
    float3 gFrustumCorner;
    float gExposureNormalizeFactor;
    float gLeafDiffuseAlgorithmMix;
    float gGiLightEvaluateScale;
};

Texture2D texShadow0 : register(t0);
Texture2D texShadow1 : register(t1);
Texture2D texShadow2 : register(t2);
Texture2D texShadow3 : register(t3);
SamplerComparisonState texShadow0_s : register(s0);
SamplerComparisonState texShadow1_s : register(s1);
SamplerComparisonState texShadow2_s : register(s2);
SamplerComparisonState texShadow3_s : register(s3);

struct LitCorner
{
    float4 Position : SV_Position;
    float4 Color : COLOR;
    float2 Texture : TEXCOORD0;
    float Shadow : SHADOW_FACTOR; // below 0: to be read for each pixel
    float3 Normal : TEXCOORD1;
    float4 Screen : TEXCOORD2;
};

/** The mean of 3 x 3 texels round a place, from four samples between them. */
float SampleShadow(Texture2D Map, SamplerComparisonState Sampler, float2 Place, float Depth)
{
    static const float LeastWeight = 0.00001;
    static const float WeightSum = 16.0;

    float2 Size;
    Map.GetDimensions(Size.x, Size.y);

    float2 Texel = Place * Size + 0.5;
    float2 Share = frac(Texel);
    float2 Base = (floor(Texel) - 0.5) / Size;
    float2 Left = max(3.0 - 2.0 * Share, LeastWeight);
    float2 Right = max(2.0 * Share + 1.0, LeastWeight);
    float2 From = ((2.0 - Share) / Left - 1.0) / Size + Base;
    float2 To = (Share / Right + 1.0) / Size + Base;

    float Sum = Left.x * Left.y * Map.SampleCmpLevelZero(Sampler, From, Depth);
    Sum += Right.x * Left.y * Map.SampleCmpLevelZero(Sampler, float2(To.x, From.y), Depth);
    Sum += Left.x * Right.y * Map.SampleCmpLevelZero(Sampler, float2(From.x, To.y), Depth);
    Sum += Right.x * Right.y * Map.SampleCmpLevelZero(Sampler, To, Depth);

    return Sum / WeightSum;
}

float3 GetPlaceInMap(uint Cascade, float3 Point)
{
    float4 Place = mul(mtx_shadow[Cascade], float4(camera_dir * camera_bias[Cascade] + Point, 1.0));

    return Place.xyz / Place.w;
}

/** The bias grows with the depth in the map. */
float GetBiasedDepth(float Depth, float Bias)
{
    static const float BiasUnit = 23.0; // the bias counts in the last bits of a depth

    return saturate(Bias * exp2(exp(Depth) - BiasUnit) + Depth);
}

float GetSunShare(uint Cascade, float3 Point)
{
    float3 Place = GetPlaceInMap(Cascade, Point);
    float Share = 0.0;

    if (Cascade == 0)
    {
        Share = SampleShadow(texShadow0, texShadow0_s, Place.xy, GetBiasedDepth(Place.z, constant_bias));
    }
    else if (Cascade == 1)
    {
        Share = SampleShadow(texShadow1, texShadow1_s, Place.xy, GetBiasedDepth(Place.z, constant_bias1));
    }
    else if (Cascade == 2)
    {
        Share = SampleShadow(texShadow2, texShadow2_s, Place.xy, GetBiasedDepth(Place.z, constant_bias2));
    }
    else
    {
        Share = SampleShadow(texShadow3, texShadow3_s, Place.xy, GetBiasedDepth(Place.z, constant_bias3));
    }

    return Share;
}

/** The mean of five places from the middle of the sprite to its corner, all in the map of the middle. */
float GetSunShareOfCorner(float3 Middle, float3 Corner)
{
    static const uint PlaceCount = 5;

    float Distance = abs(dot(Middle, gMtxView[2].xyz) + gMtxView[2].w);
    float Share = 1.0;

    if (split_count != 0 && Distance < shadow_limit.y)
    {
        uint Cascade = 0;

        [unroll]
        for (uint Split = 0; Split < 3; ++Split)
        {
            Cascade += (int)Split + 1 < split_count && Distance >= split_position[Split] ? 1 : 0;
        }

        float Sum = 0.0;

        [unroll]
        for (uint Index = 0; Index < PlaceCount; ++Index)
        {
            Sum += GetSunShare(Cascade, lerp(Middle, Corner, (float)Index / (PlaceCount - 1)));
        }

        Share = Sum / PlaceCount;
    }

    return Share;
}

LitCorner LitVertexMain(SpriteCorner Source)
{
    Corner Plain = VertexMain(Source);

    LitCorner Result;
    Result.Position = Plain.Position;
    Result.Color = Plain.Color;
    Result.Texture = Plain.Texture;
    Result.Shadow = Source.Middle.w >= 0.0 ? GetSunShareOfCorner(Source.Middle.xyz, Source.Position) : Source.Middle.w;
    Result.Normal = -Source.Detail;
    Result.Screen = Plain.Screen;

    return Result;
}

[maxvertexcount(4)]
void LitGeometryMain(lineadj LitCorner Corners[4], inout TriangleStream<LitCorner> Strip)
{
    for (uint Index = 0; Index < 4; ++Index)
    {
        Strip.Append(Corners[Index]);
    }

    Strip.RestartStrip();
}
)hlsl";

static constexpr char kLitPixelSource[] = R"hlsl(
cbuffer cbChangesEveryEffect : register(b1) // the sun
{
    float4 cAr;
    float4 cAg;
    float4 cAb;
    float4 cBr;
    float4 cBg;
    float4 cBb;
    float4 cC;
};

cbuffer cbShadowShLightHandle : register(b2) // everything else
{
    float4 cArs;
    float4 cAgs;
    float4 cAbs;
    float4 cBrs;
    float4 cBgs;
    float4 cBbs;
    float4 cCs;
};

cbuffer CbShadowVolumeTexture : register(b3)
{
    uint3 cb_volume_resolution;
    float cb_temporal_rate;
    float3 cb_volume_resolution_inv;
    float cb_far_value;
    float3 cb_view_frustum_corner;
    float cb_volume_far_distance;
    float3 cb_view_frustum_corner_prev;
    float cb_volume_near_distance_prev;
    float cb_volume_near_distance;
    float cb_volume_far_distance_prev;
    float cb_far_fade_start_distance;
};

Texture3D texShadowVolume : register(t1);
SamplerState texShadowVolume_s : register(s1);

float3 GetLight(float3 Normal, float4 A[3], float4 B[3], float3 C)
{
    float4 First = float4(Normal, 1.0);
    float4 Second = Normal.yzzx * Normal.xyzz;
    float3 Light = float3(dot(A[0], First), dot(A[1], First), dot(A[2], First));
    Light += float3(dot(B[0], Second), dot(B[1], Second), dot(B[2], Second));
    Light += C * (Normal.x * Normal.x - Normal.y * Normal.y);

    return max(Light, 0.0);
}

/** How much of the sun reaches a pixel, from the grid in front of the camera. */
float GetSunShareOfPixel(float2 Place, float DepthShare)
{
    float Distance = DepthShare * (gFarClip - gNearClip) + gNearClip;
    float Slice = saturate((Distance - cb_volume_near_distance) / (cb_volume_far_distance - cb_volume_near_distance));
    float Nearness = saturate((cb_volume_far_distance - Distance) / (cb_volume_far_distance - cb_far_fade_start_distance));

    return lerp(cb_far_value, texShadowVolume.SampleLevel(texShadowVolume_s, float3(Place, Slice), 0.0).x, Nearness);
}

[earlydepthstencil]
float4 LitMain(LitCorner Source) : SV_Target
{
    float4 SunA[3] = { cAr, cAg, cAb };
    float4 SunB[3] = { cBr, cBg, cBb };
    float4 OtherA[3] = { cArs, cAgs, cAbs };
    float4 OtherB[3] = { cBrs, cBgs, cBbs };

    float2 Place = GetPlace(Source.Screen, 0.0);
    float SunShare = Source.Shadow;

    if (SunShare < 0.0)
    {
        SunShare = GetSunShareOfPixel(Place, Source.Screen.z);
    }

    float3 Sun = GetLight(Source.Normal, SunA, SunB, cC.xyz);
    float3 Others = GetLight(Source.Normal, OtherA, OtherB, cCs.xyz);

    float4 Color = texData0.Sample(texData0_s, Source.Texture) * Source.Color;
    Color.rgb *= Sun * saturate(SunShare) + Others;
    Color.a *= GetSoftness(texData2.Sample(texData2_s, Place).x, Source.Screen);

    return Color;
}
)hlsl";

static const std::string& GetSource(void)
{
    static const std::string s_Source = std::string(kSource) + kLitSource + kLitPixelSource + GetSolidShaderSource();

    return s_Source;
}

static rhi::RefPtr<rhi::Shader> Compile(rhi::Device& Device, rhi::StageMask Stage, const char* Entry, const char* Target)
{
    static constexpr UINT kFlags = D3DCOMPILE_OPTIMIZATION_LEVEL3 | D3DCOMPILE_WARNINGS_ARE_ERRORS;

    Microsoft::WRL::ComPtr<ID3DBlob> Bytecode;
    Microsoft::WRL::ComPtr<ID3DBlob> Errors;
    const std::string& Source = GetSource();

    if (FAILED(D3DCompile(Source.data(), Source.size(), "effect_sprites", nullptr, nullptr, Entry, Target, kFlags, 0, &Bytecode, &Errors)))
    {
        capgras::Log("effect_sprites, %s: %s", Entry, Errors ? static_cast<const char*>(Errors->GetBufferPointer()) : "not compiled");
        return {};
    }

    return Device.CreateShader(Stage, { static_cast<const uint8_t*>(Bytecode->GetBufferPointer()), Bytecode->GetBufferSize() });
}

EffectProgram BuildEffectProgram(rhi::Device& Device, EffectShader Shader)
{
    const bool bIsLit = Shader == EffectShader::Lit;
    const bool bIsSolid = IsSolidShader(static_cast<uint32_t>(Shader));
    const char* PixelEntry = nullptr;

    switch (Shader)
    {
    case EffectShader::Plain:
        PixelEntry = "PlainMain";
        break;
    case EffectShader::Distortion:
        PixelEntry = "DistortionMain";
        break;
    case EffectShader::Lit:
        PixelEntry = "LitMain";
        break;
    case EffectShader::Soft:
        PixelEntry = "SoftMain";
        break;
    case EffectShader::SoftBlended:
        PixelEntry = "SoftBlendedMain";
        break;
    case EffectShader::SolidDithered:
        PixelEntry = "SolidDitheredMain";
        break;
    case EffectShader::Solid:
        PixelEntry = "SolidMain";
        break;
    case EffectShader::SolidSoftDithered:
        PixelEntry = "SolidSoftDitheredMain";
        break;
    case EffectShader::SolidSoft:
        PixelEntry = "SolidSoftMain";
        break;
    case EffectShader::SolidBandDithered:
        PixelEntry = "SolidBandDitheredMain";
        break;
    case EffectShader::SolidBand:
        PixelEntry = "SolidBandMain";
        break;
    default:
        return {};
    }

    EffectProgram Program;
    Program.m_Vertex =
        Compile(Device, rhi::StageMask_Vertex, bIsSolid ? "SolidVertexMain" : (bIsLit ? "LitVertexMain" : "VertexMain"), "vs_5_0");
    Program.m_Geometry =
        Compile(Device, rhi::StageMask_Geometry, bIsSolid ? "SolidGeometryMain" : (bIsLit ? "LitGeometryMain" : "GeometryMain"), "gs_5_0");
    Program.m_Pixel = Compile(Device, rhi::StageMask_Pixel, PixelEntry, "ps_5_0");

    return Program;
}

} // namespace tp::effect_lib
