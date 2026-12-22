#pragma once

/**
 * @brief The title scene's shaders, for TitleSceneView. Ours, not the game's: one pass where retail fills a G-buffer and lights it later.
 * The formulas are those of retail's compiled shaders, where a comment names one (read); everything else is ours.
 */
static constexpr char kTitleSceneShaderSource[] = R"hlsl(
static const float Pi = 3.14159265;
static const uint MaxLights = 16;
static const uint SampleCount = 4;
static const float3 LuminanceWeights = float3(0.2126, 0.7152, 0.0722);

// ---- What the passes share -----------------------------------------------------------------------------------------

struct Light
{
    float3 Position;
    float InverseSquaredRange;
    float3 Color;       // times the intensity, the exposure and 1 / Pi
    float ConeScale;    // 0 for a point light
    float3 Direction;
    float ConeOffset;
};

cbuffer ViewConstants : register(b0)
{
    row_major float4x4 ViewProjection;
    float3 Eye;
    float Seconds;
    float4 ClipPlane;
    float WaterHeight;
    uint LightCount;
    float2 ViewPadding;
    Light Lights[MaxLights];
};

cbuffer MaterialConstants : register(b1)
{
    row_major float4x4 World;
    float4 ColorScale;
    float4 UvLayers[3];     // scale in xy, movement a second in zw
    float3 UvRotations;
    float Distortion;
    float EmissiveIntensity;
    float AlphaThreshold;
    float2 MaterialPadding;
};

Texture2D BaseColorMap : register(t0);
Texture2D OrmMap : register(t1);
Texture2D NormalMap : register(t2);
Texture2D EmissiveMap : register(t3);
Texture2D SecondNormalMap : register(t3);
Texture2D FoamColorMap : register(t4);
Texture2D FoamMaskMap : register(t5);
Texture2D ReflectionMap : register(t6);
SamplerState MaterialSampler : register(s0);
SamplerState ScreenSampler : register(s1);

struct MeshVertex
{
    float3 Position : POSITION;
    float4 Normal : NORMAL;
    float4 Tangent : TANGENT;
    float2 TexCoord : TEXCOORD0;
};

struct Surface
{
    float4 Position : SV_Position;
    float3 WorldPosition : POSITION1;
    float3 Normal : NORMAL;
    float4 Tangent : TANGENT;
    float2 TexCoord : TEXCOORD0;
    float Clip : SV_ClipDistance0;
};

Surface MeshVs(MeshVertex Input)
{
    float4 WorldPosition = mul(World, float4(Input.Position, 1.0));

    Surface Result;
    Result.Position = mul(ViewProjection, WorldPosition);
    Result.WorldPosition = WorldPosition.xyz;
    Result.Normal = mul((float3x3)World, Input.Normal.xyz);
    Result.Tangent = float4(mul((float3x3)World, Input.Tangent.xyz), Input.Tangent.w);
    Result.TexCoord = Input.TexCoord;
    Result.Clip = dot(ClipPlane, WorldPosition);
    return Result;
}

// The texture coordinates of a layer: scaled, turned, moved (gbuffer_pass_rs_standard_p, gbuffer_pass_rs_opaque_water_p).
float2 GetLayerUv(float2 TexCoord, uint Layer)
{
    float2 Scaled = TexCoord * UvLayers[Layer].xy;
    float Sine;
    float Cosine;
    sincos(UvRotations[Layer], Sine, Cosine);
    float2 Turned = float2(Scaled.x * Cosine - Scaled.y * Sine, Scaled.y * Cosine + Scaled.x * Sine);
    return Turned + UvLayers[Layer].zw * Seconds;
}

// Two channels hold a direction; the third follows from its length.
float3 UnpackNormal(float2 Stored)
{
    float2 Slope = Stored * 2.0 - 1.0;
    return normalize(float3(Slope, sqrt(abs(1.0 - dot(Slope, Slope)))));
}

// From the texture's space into the world. The green channel points up in the picture, against V, hence the order in the cross product.
float3 GetWorldNormal(Surface Input, float3 Bent)
{
    float3 Bitangent = normalize(cross(Input.Tangent.xyz, Input.Normal) * Input.Tangent.w);
    return normalize(Bent.x * normalize(Input.Tangent.xyz) + Bent.y * Bitangent + Bent.z * normalize(Input.Normal));
}

// Where the normal changes much from pixel to pixel the surface counts as rougher, or its highlights would flicker.
float WidenRoughness(float Roughness, float3 Normal)
{
    float3 AcrossX = ddx_coarse(Normal);
    float3 AcrossY = ddy_coarse(Normal);
    float Variance = min(0.5 * (dot(AcrossX, AcrossX) + dot(AcrossY, AcrossY)), 0.18);
    return sqrt(min(Roughness * Roughness + Variance, 1.0));
}

// rs_single_spot_light_p and rs_single_point_light_p: Lambert and GGX, an inverse square falloff that ends at the range, a soft cone.
float3 ShadeLights(float3 Position, float3 Normal, float3 BaseColor, float Roughness, float Metalness)
{
    float3 ToEye = normalize(Eye - Position);
    float3 Diffuse = BaseColor * (1.0 - Metalness);
    float3 Specular = lerp(0.03, BaseColor, Metalness);
    float Edge = saturate(50.0 * dot(Specular, 0.33));
    float Alpha = max(Roughness * Roughness, 0.01);
    float SquaredAlpha = Alpha * Alpha;
    float NoV = saturate(dot(Normal, ToEye));
    float3 Sum = 0.0;

    for (uint Index = 0; Index < LightCount; ++Index)
    {
        Light Source = Lights[Index];
        float3 Offset = Source.Position - Position;
        float SquaredDistance = dot(Offset, Offset);
        float3 ToLight = Offset / sqrt(SquaredDistance);

        float Window = SquaredDistance * Source.InverseSquaredRange;
        Window = max(1.0 - Window * Window, 0.0);
        float Cone = saturate(dot(-Source.Direction, ToLight) * Source.ConeScale + Source.ConeOffset);
        float Falloff = Window * Window / max(SquaredDistance, 0.0001) * Cone * Cone;

        float3 Half = normalize(ToLight + ToEye);
        float NoL = saturate(dot(Normal, ToLight));
        float NoH = saturate(dot(Normal, Half));
        float LoH = saturate(dot(ToLight, Half));

        float Spread = (NoH * SquaredAlpha - NoH) * NoH + 1.0;
        float Distribution = SquaredAlpha / (Spread * Spread);
        float Visibility = 0.5 / max(NoL * (NoV * (1.0 - Alpha) + Alpha) + NoV * (NoL * (1.0 - Alpha) + Alpha), 0.00001);
        float3 Fresnel = lerp(Specular, Edge, pow(1.0 - LoH, 5.0));

        Sum += Source.Color * Falloff * NoL * (Diffuse + Distribution * Visibility * Fresnel) / Pi;
    }

    return Sum;
}

// ---- The materials -------------------------------------------------------------------------------------------------

// master_rs_standard
float4 StandardPs(Surface Input) : SV_Target
{
    float2 TexCoord = GetLayerUv(Input.TexCoord, 0);
    float4 BaseColor = BaseColorMap.Sample(MaterialSampler, TexCoord);
    clip(BaseColor.a - AlphaThreshold);

    float3 Orm = OrmMap.Sample(MaterialSampler, TexCoord).rgb;
    float3 Normal = GetWorldNormal(Input, UnpackNormal(NormalMap.Sample(MaterialSampler, TexCoord).xy));
    float3 Emissive = EmissiveMap.Sample(MaterialSampler, TexCoord).rgb * EmissiveIntensity;

    return float4(Emissive + ShadeLights(Input.WorldPosition, Normal, BaseColor.rgb, WidenRoughness(Orm.g, Normal), Orm.b), 1.0);
}

// master_rs_xlu_tex: no light falls on it.
float4 TransparentPs(Surface Input) : SV_Target
{
    return BaseColorMap.Sample(MaterialSampler, GetLayerUv(Input.TexCoord, 0)) * ColorScale;
}

// What the water mirrors. The mirrored view was drawn by this very camera, so a point above the water is found where its twin below would
// be. How far away the mirrored thing is, is not known; the mean over a few distances also smooths the broken edges between the waves.
float3 GetReflection(float3 Position, float3 Direction)
{
    static const uint StepCount = 12;
    static const float Nearest = 0.3; // metres
    static const float Farthest = 2.4;

    float3 Sum = 0.0;

    for (uint Index = 0; Index < StepCount; ++Index)
    {
        float Distance = lerp(Nearest, Farthest, (float(Index) + 0.5) / float(StepCount));
        float3 Hit = Position + float3(Direction.x, max(Direction.y, 0.0), Direction.z) * Distance;
        float4 Screen = mul(ViewProjection, float4(Hit.x, 2.0 * WaterHeight - Hit.y, Hit.z, 1.0));
        Sum += min(ReflectionMap.SampleLevel(ScreenSampler, Screen.xy / Screen.w * float2(0.5, -0.5) + 0.5, 0.0).rgb, 4.0);
    }

    return Sum / float(StepCount);
}

// master_rs_opaque_water. Its mirror image is ours: retail finds the reflections in the picture itself (ssr_compute).
float4 WaterPs(Surface Input) : SV_Target
{
    float3 First = UnpackNormal(NormalMap.Sample(MaterialSampler, GetLayerUv(Input.TexCoord, 0)).xy) * float3(-1.0, -1.0, 1.0);
    float3 Second = UnpackNormal(SecondNormalMap.Sample(MaterialSampler, GetLayerUv(Input.TexCoord, 1)).xy) + float3(0.0, 0.0, 1.0);
    float3 Bent = normalize(Second * dot(Second, First) - First * Second.z);
    float3 Normal = GetWorldNormal(Input, Bent);

    float2 Shifted = Input.TexCoord + (Bent.xy * 0.5 + 0.5) * Distortion;
    float3 BaseColor = BaseColorMap.Sample(MaterialSampler, Shifted).rgb;
    float3 Foam = FoamColorMap.Sample(MaterialSampler, GetLayerUv(Input.TexCoord, 2)).rgb;
    BaseColor += Foam * FoamMaskMap.Sample(MaterialSampler, Input.TexCoord).r;

    float3 Orm = OrmMap.Sample(MaterialSampler, Input.TexCoord).rgb;
    float3 Lit = ShadeLights(Input.WorldPosition, Normal, BaseColor, WidenRoughness(Orm.g, Normal), Orm.b);

    float3 ToEye = normalize(Eye - Input.WorldPosition);
    float Fresnel = lerp(0.03, 1.0, pow(1.0 - saturate(dot(Normal, ToEye)), 5.0));

    return float4(Lit + GetReflection(Input.WorldPosition, reflect(-ToEye, Normal)) * Fresnel * Orm.r, 1.0);
}

// ---- The picture ---------------------------------------------------------------------------------------------------

Texture2DMS<float4, SampleCount> SceneSamples : register(t0);

float4 ScreenVs(uint Index : SV_VertexID) : SV_Position
{
    float2 Corner = float2((Index << 1) & 2, Index & 2);
    return float4(Corner * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

// pfx_displaymap_p.12: the "Gran Turismo" curve with the constants of the title's display setting (docs/title_scene.md): a toe up to
// Start, a straight middle, a shoulder that ends at 1.
float MapLuminance(float Value)
{
    static const float Largest = 1.0;
    static const float Contrast = 1.0;
    static const float Start = 0.22;
    static const float Length = 0.4;
    static const float Toe = 1.33;

    float Straight = (Largest - Start) * Length / Contrast;
    float ShoulderStart = Start + Straight;
    float ShoulderValue = Start + Contrast * Straight;
    float Slope = Contrast * Largest / (Largest - ShoulderValue);

    float ToeShare = 1.0 - smoothstep(0.0, Start, Value);
    float ShoulderShare = step(ShoulderStart, Value);
    float ToePart = Start * pow(Value / Start, Toe);
    float Middle = Start + Contrast * (Value - Start);
    float Shoulder = Largest - (Largest - ShoulderValue) * exp(-Slope * (Value - ShoulderStart) / Largest);

    return ToePart * ToeShare + Middle * (1.0 - ToeShare - ShoulderShare) + Shoulder * ShoulderShare;
}

// The curve changes the luminance alone and keeps the hue, as retail's does. It comes before the mean of the samples, or an edge against
// a bright light would keep its steps.
float4 PicturePs(float4 Position : SV_Position) : SV_Target
{
    float3 Color = 0.0;

    for (uint Index = 0; Index < SampleCount; ++Index)
    {
        float3 Sampled = max(SceneSamples.Load(int2(Position.xy), Index).rgb, 0.0);
        float Luminance = max(dot(Sampled, LuminanceWeights), 0.00001);
        Color += saturate(Sampled / Luminance * MapLuminance(Luminance)) / float(SampleCount);
    }

    // This view of the back buffer has no sRGB format, so the colours are encoded here (IEC 61966-2-1); the noise hides the steps in dark
    // gradients.
    float3 Encoded = Color <= 0.0031308 ? Color * 12.92 : 1.055 * pow(Color, 1.0 / 2.4) - 0.055;
    float Noise = frac(52.9829189 * frac(dot(Position.xy, float2(0.06711056, 0.00583715))));
    return float4(Encoded + (Noise - 0.5) / 255.0, 1.0);
}
)hlsl";
