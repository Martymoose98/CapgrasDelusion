#include "libtp/gx/KawaseBloomPass.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "capgras/Log.h"
#include "libtp/gx/ResShader.h"

namespace tp::gx
{

static constexpr rhi::Format kTargetFormat = static_cast<rhi::Format>(43); // R11G11B10_FLOAT, 0x1408FF187 (read)
static constexpr float kBrightnessScale = 0.5f;                            // 0x1409010B0 (read)
static constexpr float kFirstLevelScale = 0.25f;                           // of quality 1: 0x140D4F060 (read)
static constexpr uint8_t kBuiltQuality = 1;                                // the other one starts at an eighth, with 7 or 15 samples
static constexpr uint32_t kGaussSampleCount = 5;                           // pfx_gauss_5_p
static constexpr uint32_t kGaussSideCount = (kGaussSampleCount - 1) / 2;
static constexpr uint32_t kVertexCount = 3;

/** @brief The input of pfx_vv: a corner on the screen and its place in the picture. */
struct ScreenVertex
{
    float m_Position[2];
    float m_TexCoord[2];
};

static constexpr ScreenVertex kTriangle[kVertexCount] = {
    { { -1.0f, 1.0f }, { 0.0f, 0.0f } },
    { { 3.0f, 1.0f }, { 2.0f, 0.0f } },
    { { -1.0f, -3.0f }, { 0.0f, 2.0f } },
};

static constexpr D3D11_INPUT_ELEMENT_DESC kInputElements[] = {
    { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(ScreenVertex, m_Position), D3D11_INPUT_PER_VERTEX_DATA, 0 },
    { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(ScreenVertex, m_TexCoord), D3D11_INPUT_PER_VERTEX_DATA, 0 },
};

/** @brief CbBloom of pfx_bloom_brightness_p. */
struct BrightnessConstants
{
    float m_Threshold;
    float m_UpperLimit;
    float m_Intensity;
    float m_Padding;
};

/** @brief CbBlur of the pfx_gauss shaders: up to 16 samples; two of the offsets share a register. */
struct GaussConstants
{
    float m_Weights[16];
    float m_Offsets[16][2];
};

/** @brief The constants of pfx_bloom_weighted_composite_p. */
struct UpscaleConstants
{
    float m_SourceSize[2];
    float m_SourcePixel[2];
    float m_Weight;
    float m_Padding[3];
};

/**
 * @brief The weights of a Gauss curve, which add up to 1, and where its samples lie: in the middle, and half a pixel, one and a half and so
 * on to both sides. 0x1408FF870 (read).
 */
static GaussConstants MakeGauss(uint32_t Width, uint32_t Height, bool IsDown, float Deviation)
{
    const float StepX = IsDown ? 0.0f : 1.0f / static_cast<float>(Width);
    const float StepY = IsDown ? 1.0f / static_cast<float>(Height) : 0.0f;

    GaussConstants Result = {};
    Result.m_Weights[0] = 1.0f;
    float Sum = Result.m_Weights[0];

    for (uint32_t Side = 1; Side <= kGaussSideCount; ++Side)
    {
        const float Distance = static_cast<float>(Side);
        const float Weight = std::exp(-Distance * Distance / (2.0f * Deviation * Deviation));
        const float Offset = Distance - 0.5f; // between two pixels, so that one sample reads both
        const uint32_t Opposite = Side + kGaussSideCount;

        Result.m_Weights[Side] = Weight;
        Result.m_Offsets[Side][0] = Offset * StepX;
        Result.m_Offsets[Side][1] = Offset * StepY;

        Result.m_Weights[Opposite] = Weight;
        Result.m_Offsets[Opposite][0] = -Offset * StepX;
        Result.m_Offsets[Opposite][1] = -Offset * StepY;
        Sum += 2.0f * Weight;
    }

    for (float& Weight : Result.m_Weights)
    {
        Weight /= Sum;
    }

    return Result;
}

bool KawaseBloomPass::Initialize(rhi::Device& Device, const res::ResourcePack& Shaders)
{
    m_pDevice = &Device;

    const auto CreatePipeline = [&](const char* PixelShaderName, rhi::BlendMode Blend)
    {
        auto* VertexFile = dynamic_cast<ResShader*>(Shaders.Find(fnd::HashTextPtr("pfx_vv.shbin")));
        auto* PixelFile = dynamic_cast<ResShader*>(Shaders.Find(fnd::HashTextPtr(PixelShaderName)));

        if (VertexFile == nullptr || PixelFile == nullptr || !VertexFile->GetShader() || !PixelFile->GetShader())
        {
            capgras::Log("%s: no shader %s", kShaderPackName, PixelShaderName);
            return rhi::RefPtr<rhi::PipelineState>();
        }

        rhi::PipelineDesc Desc;
        Desc.m_VertexShader = VertexFile->GetShader();
        Desc.m_PixelShader = PixelFile->GetShader();
        Desc.m_InputElements = kInputElements;
        Desc.m_Blend = Blend;

        return Device.CreatePipelineState(Desc);
    };

    m_BrightnessPipeline = CreatePipeline("pfx_bloom_brightness_p.shbin", rhi::BlendMode::Opaque);
    m_GaussPipeline = CreatePipeline("pfx_gauss_5_p.shbin", rhi::BlendMode::Opaque);

    // Added to what is there (inferred): the last step divides by 1 + w + w^2 + w^3, the sum of the weights that this gives.
    m_UpscalePipeline = CreatePipeline("pfx_bloom_weighted_composite_p.shbin", rhi::BlendMode::Add);
    m_Sampler = Device.CreateSampler(rhi::SamplerDesc());

    const auto Vertices = Device.CreateBuffer({ rhi::BufferKind::Vertex, sizeof(kTriangle), 1, kTriangle });
    m_Triangle = Vertices ? Device.CreateVertexBufferView(*Vertices, 0, sizeof(ScreenVertex)) : rhi::RefPtr<rhi::VertexBufferView>();

    return m_BrightnessPipeline && m_GaussPipeline && m_UpscalePipeline && m_Sampler && m_Triangle;
}

void KawaseBloomPass::Finalize(void)
{
    m_Steps.clear();
    m_Targets = {};
    m_Bright = {};
    m_Triangle.Reset();
    m_Sampler.Reset();
    m_UpscalePipeline.Reset();
    m_GaussPipeline.Reset();
    m_BrightnessPipeline.Reset();
    m_pDevice = nullptr;
}

bool KawaseBloomPass::CreateTarget(Target& Result, uint32_t Width, uint32_t Height)
{
    rhi::TextureDesc Desc;
    Desc.m_Flags = rhi::TextureFlag_RenderTarget | rhi::TextureFlag_ShaderResource;
    Desc.m_Width = std::max(Width, 1u);
    Desc.m_Height = std::max(Height, 1u);
    Desc.m_Format = kTargetFormat;

    const rhi::RefPtr<rhi::Texture> Texture = m_pDevice->CreateTexture("kawase_bloom", Desc);
    const rhi::RefPtr<rhi::RenderTargetView> View = Texture ? m_pDevice->CreateRenderTargetView(*Texture)
                                                            : rhi::RefPtr<rhi::RenderTargetView>();

    if (!View)
    {
        return false;
    }

    Result.m_View = m_pDevice->CreateTextureView(*Texture);
    Result.m_Lump = rhi::RefPtr<rhi::DrawLump>::Adopt(new rhi::DrawLump({ &View, 1 }, {}));
    Result.m_Width = Desc.m_Width;
    Result.m_Height = Desc.m_Height;

    return static_cast<bool>(Result.m_View);
}

bool KawaseBloomPass::AddStep(const Target& Into, const rhi::PipelineState& Pipeline, const rhi::RefPtr<rhi::TextureView>& Source,
                              const void* Constants, uint32_t ConstantSize)
{
    const auto Buffer = m_pDevice->CreateBuffer({ rhi::BufferKind::Constant, ConstantSize, 1, Constants });
    const auto View = Buffer ? m_pDevice->CreateConstantBufferView(*Buffer, 0) : rhi::RefPtr<rhi::ConstantBufferView>();

    if (!View)
    {
        return false;
    }

    Step Result;
    Result.m_pTarget = &Into;
    Result.m_pPipeline = &Pipeline;
    Result.m_Descriptors = rhi::RefPtr<rhi::DescriptorSet>::Adopt(new rhi::DescriptorSet());
    Result.m_Descriptors->SetConstants(0, rhi::StageMask_Pixel, View);
    Result.m_Descriptors->SetTexture(0, rhi::StageMask_Pixel, Source);
    Result.m_Descriptors->SetSampler(0, rhi::StageMask_Pixel, m_Sampler);
    m_Steps.push_back(std::move(Result));

    return true;
}

bool KawaseBloomPass::CreateTargets(const BloomSetting& Setting, const rhi::RefPtr<rhi::TextureView>& Picture, uint32_t Width,
                                    uint32_t Height)
{
    m_Steps.clear();

    if (Setting.m_Kind != BloomKind::Kawase || Setting.m_Quality != kBuiltQuality)
    {
        capgras::Log("a bloom of kind %u and quality %u is not built", static_cast<uint32_t>(Setting.m_Kind), Setting.m_Quality);
        return false;
    }

    const auto Scale = [](uint32_t Size, float Factor) { return static_cast<uint32_t>(static_cast<float>(Size) * Factor); };

    // 0x1409012B4 (read): the bright parts.
    const BrightnessConstants Brightness = { Setting.m_Threshold, Setting.m_UpperLimit, Setting.m_Intensity };

    if (!CreateTarget(m_Bright, Scale(Width, kBrightnessScale), Scale(Height, kBrightnessScale)) ||
        !AddStep(m_Bright, *m_BrightnessPipeline, Picture, &Brightness, sizeof(Brightness)))
    {
        return false;
    }

    // 0x1408FF220 (read): four sizes, each across and then down, each from the one before.
    uint32_t LevelWidth = Scale(Width, kFirstLevelScale);
    uint32_t LevelHeight = Scale(Height, kFirstLevelScale);
    const rhi::RefPtr<rhi::TextureView>* Source = &m_Bright.m_View;

    for (uint32_t Index = 0; Index < m_Targets.size(); ++Index)
    {
        const bool IsDown = Index % 2 != 0;
        const float Deviation = Index < 2 ? Setting.m_Deviation : 2.0f * Setting.m_Deviation;
        Target& Into = m_Targets[Index];

        if (!CreateTarget(Into, LevelWidth, LevelHeight))
        {
            return false;
        }

        const GaussConstants Gauss = MakeGauss(Into.m_Width, Into.m_Height, IsDown, Deviation);

        if (!AddStep(Into, *m_GaussPipeline, *Source, &Gauss, sizeof(Gauss)))
        {
            return false;
        }

        Source = &Into.m_View;
        LevelWidth = IsDown ? LevelWidth / 2 : LevelWidth;
        LevelHeight = IsDown ? LevelHeight / 2 : LevelHeight;
    }

    // 0x1408FF4F0 (read): from the smallest to the largest, each is added to the next.
    float WeightSum = 1.0f;

    for (size_t Index = m_Targets.size() - 1; Index > 1; Index -= 2)
    {
        const Target& Smaller = m_Targets[Index];
        const float SizeX = static_cast<float>(Smaller.m_Width);
        const float SizeY = static_cast<float>(Smaller.m_Height);
        const UpscaleConstants Upscale = { { SizeX, SizeY }, { 1.0f / SizeX, 1.0f / SizeY }, Setting.m_LevelWeight };
        WeightSum += std::pow(Setting.m_LevelWeight, static_cast<float>(Index / 2));

        if (!AddStep(m_Targets[Index - 2], *m_UpscalePipeline, Smaller.m_View, &Upscale, sizeof(Upscale)))
        {
            return false;
        }
    }

    // 0x1408FF66F (read), with the product that pfx_kawase_bloom_composite_p makes of it.
    m_BlurFactor = Setting.m_Intensity / WeightSum * Setting.m_BlurRate;
    m_BaseFactor = Setting.m_BaseRate;

    return true;
}

void KawaseBloomPass::Record(rhi::CommandList& Commands) const
{
    Commands.BeginEvent(L"KawaseBloomPass");

    for (const Step& Next : m_Steps)
    {
        const D3D11_VIEWPORT Viewport = {
            0.0f, 0.0f, static_cast<float>(Next.m_pTarget->m_Width), static_cast<float>(Next.m_pTarget->m_Height), 0.0f, 1.0f,
        };

        Commands.SetViewports({ &Viewport, 1 });
        Commands.BeginRenderPass(*Next.m_pTarget->m_Lump);
        Commands.SetPipelineState(*Next.m_pPipeline);
        Commands.SetDescriptorSet(*Next.m_Descriptors);
        Commands.SetVertexBuffer(*m_Triangle);
        Commands.Draw(kVertexCount);
        Commands.EndRenderPass();
    }

    Commands.EndEvent();
}

} // namespace tp::gx
