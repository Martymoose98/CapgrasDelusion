#include "libtp/effect_lib/EffectSolidShaders.h"

namespace tp::effect_lib
{

/**
 * @brief Written after the code of retail's shaders 14 to 19, which share the vertex and the geometry shader; the names of the constants
 * and textures are theirs. The light of the probes is that of every mesh without a lightmap.
 */
static constexpr char kSolidSource[] = R"hlsl(
cbuffer SystemCbLightProbe : register(b5)
{
    float3 gProbeIndirectionClipmapScale;
    float3 gProbeIndirectionClipmapOrigin;
    float3 gProbeIndirectionTextureSize;
    int gProbeLodMin;
    float3 gProbeAtlasBlockScale;
    float gProbeLodDistance;
};

Texture2D texData3 : register(t3); // light of its own; 0 is the colour, 1 occlusion, roughness and metal, 2 the normals
Texture2D texData4 : register(t4); // the depth, as a part of zFar
Texture3D texProbeIndirection : register(t5);
Texture3D texProbeCoeffR : register(t6);
Texture3D texProbeCoeffG : register(t7);
Texture3D texProbeCoeffB : register(t8);
SamplerState texData3_s : register(s3);
SamplerState texData4_s : register(s4);
SamplerState texProbeIndirection_s : register(s5);
SamplerState texProbeCoeffR_s : register(s6);

struct SolidSpriteCorner
{
    float3 Position : POSITION;
    float4 Color : COLOR;
    float2 Texture : TEXCOORD0;
    float3 Normal : TEXCOORD1;
    float3 Tangent : TANGENT;
    float4 Surface : TEXCOORD2; // x: its kind
};

struct SolidCorner
{
    float4 Position : SV_Position;
    float4 Color : COLOR;
    float3 Texture : TEXCOORD0; // z: the kind of the surface
    float3 Place : TEXCOORD1;
    float3 Tangent : TANGENT;
    float3 Binormal : BINORMAL;
    float3 Normal : NORMAL;
    float4 Screen : TEXCOORD2;
};

struct GBufferPixel
{
    float4 Color : SV_Target0; // w: the kind of the surface
    float4 Material : SV_Target1;
    float3 Light : SV_Target2;
    float4 Normal : SV_Target3;
    float4 Other : SV_Target4;
};

SolidCorner SolidVertexMain(SolidSpriteCorner Source)
{
    static const float LeastInFog = 0.02;

    SolidCorner Result;
    Result.Position = mul(Projection, float4(Source.Position, 1.0));
    Result.Color = Source.Color;
    Result.Color.a *= clamp((FogFar - Result.Position.w) * FogDistanceRev, LeastInFog, 1.0);
    Result.Texture = float3(Source.Texture, Source.Surface.x);
    Result.Place = Source.Position;
    Result.Tangent = Source.Tangent;
    Result.Binormal = cross(Source.Tangent, Source.Normal);
    Result.Normal = Source.Normal;
    Result.Screen = float4(Result.Position.xy, Result.Position.z / zFar, Result.Position.w);

    return Result;
}

[maxvertexcount(4)]
void SolidGeometryMain(lineadj SolidCorner Corners[4], inout TriangleStream<SolidCorner> Strip)
{
    for (uint Index = 0; Index < 4; ++Index)
    {
        Strip.Append(Corners[Index]);
    }

    Strip.RestartStrip();
}

/** The threshold of a pixel: every fourth has the same. */
float GetPatternAt(float2 Pixel)
{
    static const float PatternSize = 4.0;
    static const float Pattern[16] = { 0.37647, 0.8745, 0.50196, 0.95,    0.62352, 0.12549, 0.75294, 0.25098,
                                       0.43921, 0.93725, 0.31372, 0.81568, 0.68627, 0.18823, 0.5647,  0.06274 };

    uint2 Cell = (uint2)fmod(Pixel, PatternSize);

    return Pattern[Cell.x * 4 + Cell.y];
}

float GetDepthBehind(float4 Screen)
{
    return texData4.Sample(texData4_s, GetPlace(Screen, 0.0)).x;
}

/** 0 at a surface behind it and far in front of one. */
float GetBand(float SceneDepth, float4 Screen)
{
    float Distance = SceneDepth - Screen.z;
    float Band = max(min(Distance * zAlphaRevStart, 1.0) * (1.0 - min(abs(Distance) * zAlphaRevEnd, 1.0)), 0.0);

    return Band * Band;
}

/** What is left of a texture's opacity: nothing below what the colour lacks. */
void CutAway(float TextureOpacity, float Opacity)
{
    if (TextureOpacity - (1.0 - Opacity) <= 0.0)
    {
        discard;
    }
}

void CutByPattern(float Opacity, float4 Position)
{
    if (Opacity < GetPatternAt(Position.xy))
    {
        discard;
    }
}

/** One colour of the light from everywhere: x is its mean, y to w where it comes from. Not linear, so that it is never below 0. */
float GetProbeLight(float4 Coefficients, float3 Normal)
{
    static const float LargestHalf = 65504.0;

    float Length = length(Coefficients.yzw);
    float Result = Coefficients.x;

    if (Length != 0.0)
    {
        float Toward = saturate(dot(Normal, Coefficients.yzw / Length) * 0.5 + 0.5);
        float Ratio = Length / Coefficients.x;
        float Even = (1.0 - Ratio) / (1.0 + Ratio);
        float2 Terms = Ratio * 2.0 + float2(1.0, 2.0);
        float Peak = min(pow(Toward, Terms.x), LargestHalf);
        Result = (Even * (1.0 - Terms.y * Peak) + Peak * Terms.y) * Coefficients.x;
    }

    return Result;
}

/** The light of the probes at a place: a grid of blocks, coarser with the distance, says where in the atlas they are. */
float3 GetProbeLight(float3 Place, float3 Normal)
{
    static const float LargestLevel = 6.0;
    static const float LevelCount = 7.0;
    static const float Nearer = -0.001;
    static const float ByteScale = 255.0;
    static const float ProbesInside = 2.0 / 3.0; // from the middle of the first of three to that of the last
    static const float HalfProbe = 1.0 / 6.0;

    float3 Way = Place - gCameraPos;
    float Level = ceil(clamp(log2(length(Way) / gProbeLodDistance), 0.0, LargestLevel));
    Level = min(max(Level, (float)gProbeLodMin), LargestLevel);

    float3 At = Place * gProbeIndirectionClipmapScale + normalize(Way) * Nearer;
    float3 Away = abs(At - gProbeIndirectionClipmapOrigin);
    Level = max(Level, floor(max(log2(max(Away.z, max(Away.y, Away.x)) * 4.0), 0.0)));

    float3 Cell = frac(At / exp2(Level));
    float3 Size = gProbeIndirectionTextureSize * float3(1.0, 1.0, LevelCount);
    float3 Texel = (floor(float3(Cell.xy, (Cell.z + Level) / LevelCount) * Size) + 0.5) / Size;
    float4 Block = texProbeIndirection.SampleLevel(texProbeIndirection_s, Texel, 0.0) * ByteScale;
    float3 Inside = frac(At * (gProbeIndirectionTextureSize / Block.w));
    float3 InAtlas = (Inside * ProbesInside + Block.xyz + HalfProbe) * gProbeAtlasBlockScale;

    float3 Light;
    Light.r = GetProbeLight(texProbeCoeffR.Sample(texProbeCoeffR_s, InAtlas), Normal);
    Light.g = GetProbeLight(texProbeCoeffG.Sample(texProbeCoeffR_s, InAtlas), Normal);
    Light.b = GetProbeLight(texProbeCoeffB.Sample(texProbeCoeffR_s, InAtlas), Normal);

    return max(Light, 0.0);
}

GBufferPixel WriteSurface(SolidCorner Source, float3 Color, float3 InTexture, bool bIsFront)
{
    static const float GreatestKind = 255.0;

    float3 Material = texData1.Sample(texData1_s, Source.Texture.xy).rgb;
    float3 OwnLight = texData3.Sample(texData3_s, Source.Texture.xy).rgb;

    InTexture = normalize(InTexture);
    float3 Normal = normalize(InTexture.x * Source.Tangent + InTexture.y * Source.Binormal + InTexture.z * Source.Normal);
    Normal = bIsFront ? -Normal : Normal;

    float3 Light = Color * (1.0 - Material.z) * (gExposureNormalizeFactor * gGiLightEvaluateScale) * Material.x;
    Light *= GetProbeLight(Source.Place, Normal);

    GBufferPixel Result;
    Result.Color = float4(Color, (float)(uint)round(Source.Texture.z) / GreatestKind);
    Result.Material = float4(Material, 0.0);
    Result.Light = OwnLight * Source.Color.rgb + Light;
    Result.Normal = float4(Normal * 0.5 + 0.5, 0.0);
    Result.Other = 0.0;

    return Result;
}

float3 GetNormalInTexture(float2 Place)
{
    return texData2.Sample(texData2_s, Place).xyz * 2.0 - 1.0;
}

/** From a texture that has only x and y. */
float3 GetNormalFromTwo(float2 Place)
{
    float2 Normal = texData2.Sample(texData2_s, Place).xy * 2.0 - 1.0;

    return float3(Normal, sqrt(abs(1.0 - dot(Normal, Normal))));
}

static const float LeastAlpha = 0.0001; // so that a pixel with all of its opacity passes every threshold

GBufferPixel SolidDitheredMain(SolidCorner Source, bool bIsFront : SV_IsFrontFace)
{
    float4 Color = texData0.Sample(texData0_s, Source.Texture.xy);
    CutByPattern(Color.a * (Source.Color.a + LeastAlpha), Source.Position);

    return WriteSurface(Source, Color.rgb, GetNormalInTexture(Source.Texture.xy), bIsFront);
}

GBufferPixel SolidMain(SolidCorner Source, bool bIsFront : SV_IsFrontFace)
{
    float4 Color = texData0.Sample(texData0_s, Source.Texture.xy);
    CutAway(Color.a, Source.Color.a);

    return WriteSurface(Source, Color.rgb, GetNormalInTexture(Source.Texture.xy), bIsFront);
}

GBufferPixel SolidSoftDitheredMain(SolidCorner Source, bool bIsFront : SV_IsFrontFace)
{
    float Softness = GetSoftness(GetDepthBehind(Source.Screen), Source.Screen);
    float4 Color = texData0.Sample(texData0_s, Source.Texture.xy);
    CutByPattern(Softness * ((Source.Color.a + LeastAlpha) * Color.a), Source.Position);

    return WriteSurface(Source, Color.rgb, GetNormalInTexture(Source.Texture.xy), bIsFront);
}

GBufferPixel SolidSoftMain(SolidCorner Source, bool bIsFront : SV_IsFrontFace)
{
    float Softness = GetSoftness(GetDepthBehind(Source.Screen), Source.Screen);
    float4 Color = texData0.Sample(texData0_s, Source.Texture.xy);
    CutAway(Color.a, Source.Color.a);
    CutByPattern(Softness, Source.Position);

    return WriteSurface(Source, Color.rgb, GetNormalInTexture(Source.Texture.xy), bIsFront);
}

GBufferPixel SolidBandDitheredMain(SolidCorner Source, bool bIsFront : SV_IsFrontFace)
{
    float Band = GetBand(GetDepthBehind(Source.Screen), Source.Screen);
    float4 Color = texData0.Sample(texData0_s, Source.Texture.xy);
    CutByPattern(Band * ((Source.Color.a + LeastAlpha) * Color.a), Source.Position);

    return WriteSurface(Source, Color.rgb, GetNormalInTexture(Source.Texture.xy), bIsFront);
}

GBufferPixel SolidBandMain(SolidCorner Source, bool bIsFront : SV_IsFrontFace)
{
    float Band = GetBand(GetDepthBehind(Source.Screen), Source.Screen);
    float4 Color = texData0.Sample(texData0_s, Source.Texture.xy);
    CutAway(Color.a, Source.Color.a);
    CutByPattern(Band, Source.Position);

    return WriteSurface(Source, Color.rgb, GetNormalFromTwo(Source.Texture.xy), bIsFront);
}
)hlsl";

const char* GetSolidShaderSource(void) noexcept
{
    return kSolidSource;
}

} // namespace tp::effect_lib
