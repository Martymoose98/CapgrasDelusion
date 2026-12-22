#include "game/TitleBloom.h"

#include "capgras/Log.h"
#include "libtp/gx/BrightnessPass.h"

using tp::gx::KawaseBloomPass;

static constexpr float kFirstLevelScale = 0.25f; // of quality 1
static constexpr uint8_t kBuiltQuality = 1;      // the title's
static constexpr uint32_t kGaussSampleCount = 5; // pfx_gauss_5_p

bool TitleBloom::Initialize(tp::rhi::Device& Device, const tp::res::ResourcePack& Shaders)
{
    m_pDevice = &Device;
    m_Sampler = Device.CreateSampler(tp::rhi::SamplerDesc());

    tp::rhi::PipelineDesc State;
    State.m_VertexShader = tp::rs::FindShader(Shaders, "pfx_vv.shbin");
    tp::rhi::PipelineDesc Adding = State;
    Adding.m_Blend = tp::rhi::BlendMode::Add;

    return State.m_VertexShader && m_Sampler && m_Triangle.Initialize(Device) &&
           m_Brightness.Initialize(Device, Shaders, "pfx_bloom_brightness_p.shbin", State) &&
           m_Gauss.Initialize(Device, Shaders, "pfx_gauss_5_p.shbin", State) &&
           m_Upscale.Initialize(Device, Shaders, "pfx_bloom_weighted_composite_p.shbin", Adding);
}

void TitleBloom::Finalize(void)
{
    m_Steps.clear();
    m_Targets = {};
    m_Bright = {};
    m_Sampler.Reset();
    m_Triangle = {};
    m_Upscale = {};
    m_Gauss = {};
    m_Brightness = {};
    m_pDevice = nullptr;
}

bool TitleBloom::AddStep(const tp::gx::PictureTarget& Into, const tp::rs::ScreenProgram& Program, const char* SourceName,
                         const tp::rhi::RefPtr<tp::rhi::TextureView>& Source, const char* ConstantsName, const void* Constants,
                         uint32_t ConstantSize)
{
    const auto Buffer = m_pDevice->CreateBuffer({ tp::rhi::BufferFlag_Constant, ConstantSize, 1, Constants });

    if (!Buffer)
    {
        return false;
    }

    Step Result = { &Into, &Program, Program.CreateSet() };
    Result.m_Set->SetTexture(SourceName, Source, m_Sampler);
    Result.m_Set->SetConstants(ConstantsName, m_pDevice->CreateConstantBufferView(*Buffer, 0));
    m_Steps.push_back(std::move(Result));

    return true;
}

bool TitleBloom::CreateTargets(const tp::gx::BloomSetting& Setting, const tp::rhi::RefPtr<tp::rhi::TextureView>& Picture, uint32_t Width,
                               uint32_t Height)
{
    m_Steps.clear();

    if (Setting.m_Kind != tp::gx::BloomKind::Kawase || Setting.m_Quality != kBuiltQuality)
    {
        capgras::Log("a bloom of kind %u and quality %u is not built", static_cast<uint32_t>(Setting.m_Kind), Setting.m_Quality);
        return false;
    }

    const auto CreateTarget = [&](tp::gx::PictureTarget& Target, tp::rhi::Format Format, float Scale)
    {
        return Target.Initialize(*m_pDevice, "title_bloom", Format, static_cast<uint32_t>(static_cast<float>(Width) * Scale),
                                 static_cast<uint32_t>(static_cast<float>(Height) * Scale));
    };

    // 0x1409012B4 (read): the bright parts. Retail's target for them has 16 bits a colour.
    const tp::gx::CbBloomBrightness Brightness = { Setting.m_Threshold, Setting.m_UpperLimit, Setting.m_Intensity };

    if (!CreateTarget(m_Bright, tp::gx::kPictureFormat, tp::gx::BrightnessPass::kScale) ||
        !AddStep(m_Bright, m_Brightness, "texSrc", Picture, "CbBloom", &Brightness, sizeof(Brightness)))
    {
        return false;
    }

    // 0x1408FF220 (read): four sizes, each across and then down, each from the one before.
    float Scale = kFirstLevelScale;
    const tp::gx::PictureTarget* Source = &m_Bright;

    for (uint32_t Index = 0; Index < m_Targets.size(); ++Index)
    {
        const bool IsDown = Index % 2 != 0;
        const float Deviation = Index < 2 ? Setting.m_Deviation : 2.0f * Setting.m_Deviation;
        tp::gx::PictureTarget& Into = m_Targets[Index];

        if (!CreateTarget(Into, KawaseBloomPass::kBlurFormat, Scale))
        {
            return false;
        }

        const tp::gx::CbBlur Blur = KawaseBloomPass::MakeGauss(kGaussSampleCount, Into.m_Width, Into.m_Height, IsDown, Deviation);

        if (!AddStep(Into, m_Gauss, "ColorBuffer", Source->m_View, "CbBlur", &Blur, sizeof(Blur)))
        {
            return false;
        }

        Source = &Into;
        Scale = IsDown ? Scale / 2.0f : Scale;
    }

    // 0x1408FF4F0 (read): from the smallest to the largest, each is added to the next.
    for (size_t Index = m_Targets.size() - 1; Index > 1; Index -= 2)
    {
        const tp::gx::PictureTarget& Smaller = m_Targets[Index];
        const float SizeX = static_cast<float>(Smaller.m_Width);
        const float SizeY = static_cast<float>(Smaller.m_Height);
        const tp::gx::CbBloomWeightedComposite Upscale = { { SizeX, SizeY }, { 1.0f / SizeX, 1.0f / SizeY }, Setting.m_LevelWeight };

        if (!AddStep(m_Targets[Index - 2], m_Upscale, "colorMap0", Smaller.m_View, "CbBloomWeightedComposite", &Upscale, sizeof(Upscale)))
        {
            return false;
        }
    }

    // 0x1408FF66F (read), with the product that pfx_kawase_bloom_composite_p makes of it.
    m_BlurFactor = Setting.m_Intensity / KawaseBloomPass::GetWeightSum(Setting.m_LevelWeight) * Setting.m_BlurRate;
    m_BaseFactor = Setting.m_BaseRate;

    return true;
}

void TitleBloom::Record(tp::rhi::CommandList& Commands) const
{
    Commands.BeginEvent(L"KawaseBloomPass");

    for (const Step& Next : m_Steps)
    {
        Next.m_pTarget->Begin(Commands);
        Next.m_pProgram->Draw(Commands, *Next.m_Set, m_Triangle);
        Commands.EndRenderPass();
    }

    Commands.EndEvent();
}
