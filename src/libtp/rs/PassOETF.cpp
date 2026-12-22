#include "libtp/rs/PassOETF.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "libtp/gx/GxCentral.h"

namespace tp::rs
{

/** @brief The names and the layout are the shader's, by its reflection. */
struct CbOETF
{
    float m_MaxLuminance = 200.0f; // nits of a 1 on an HDR10 screen, in 0x1408B2F50 (read)
    float m_Padding4[3] = {};
    float m_ColorMatrix[4][4] = {}; // only for shaders that the pass does not load
};

static_assert(sizeof(CbOETF) == 80);

bool PassOETF::Initialize(rhi::Device& Device, const gx::PfxSystem& Effects)
{
    static constexpr float kBlack[4] = {};

    for (uint32_t Index = 0; Index < kProgramCount; ++Index)
    {
        char Name[64];
        snprintf(Name, sizeof(Name), "pfx_manual_apply_oetf_p.%u.shbin", Index);

        if (!Effects.CreateProgram(m_Programs[Index], Name))
        {
            return false;
        }
    }

    m_Constants = Device.CreateBuffer({ rhi::BufferFlag_Constant, sizeof(CbOETF), kFramesInFlight });
    m_BarColor = Device.CreateBuffer({ rhi::BufferFlag_Constant, sizeof(kBlack), 1, kBlack });

    return m_Constants && m_BarColor && Effects.CreateProgram(m_Copy, "copy_buffer_p.shbin") &&
           Effects.CreateProgram(m_Bars, "draw_constant_color_p.shbin");
}

PassOETF::Rectangle PassOETF::FitPicture(uint32_t WindowWidth, uint32_t WindowHeight, uint32_t PictureWidth,
                                         uint32_t PictureHeight) noexcept
{
    static constexpr float kAspectWidth = 16.0f;
    static constexpr float kAspectHeight = 9.0f;
    static constexpr float kWideAspect = 1.778f; // from here on the bars are at the sides

    const float Width = static_cast<float>(WindowWidth);
    const float Height = static_cast<float>(WindowHeight);
    const auto GetStart = [](float Window, uint32_t Picture)
    { return std::abs(std::floor(Window * 0.5f - static_cast<float>(Picture) * 0.5f)); };

    Rectangle Result = { GetStart(Width, PictureWidth), GetStart(Height, PictureHeight), Width, Height };

    if (Width / Height >= kWideAspect)
    {
        Result.m_Width = std::floor(Height * kAspectWidth / kAspectHeight);
    }
    else
    {
        Result.m_Height = std::floor(Width * kAspectHeight / kAspectWidth);
    }

    return Result;
}

void PassOETF::Record(rhi::CommandList& Commands, const gx::PfxSystem& Effects, const gx::PictureTarget& Picture,
                      const rhi::DrawLump& Window, uint32_t WindowWidth, uint32_t WindowHeight, uint32_t FrameSlot)
{
    using PassSampler = gx::MaterialPipelineInitializerBase::PassSampler;

    rhi::Device& Device = Effects.GetDevice();
    const gx::PfxSettings& Settings = Effects.GetSettings();
    const Rectangle Place = FitPicture(WindowWidth, WindowHeight, Picture.m_Width, Picture.m_Height);
    const float Width = static_cast<float>(WindowWidth);
    const float Height = static_cast<float>(WindowHeight);
    const float Right = Place.m_X + Place.m_Width;
    const float Bottom = Place.m_Y + Place.m_Height;

    const rhi::RefPtr<rhi::DescriptorSet> Black = m_Bars.CreateSet();
    Black->SetConstants("CbDrawConstantColor", Device.CreateConstantBufferView(*m_BarColor, 0));

    const auto DrawBar = [&](float X, float Y, float BarWidth, float BarHeight)
    {
        if (BarWidth > 0.0f && BarHeight > 0.0f)
        {
            gx::SetViewport(Commands, X, Y, BarWidth, BarHeight);
            m_Bars.Draw(Commands, *Black, Effects.GetTriangle());
        }
    };

    Commands.BeginEvent(L"OETF");
    Commands.BeginRenderPass(Window);
    DrawBar(0.0f, Bottom, Width, std::floor(Height - Bottom));
    DrawBar(0.0f, 0.0f, Width, Place.m_Y);
    DrawBar(Right, 0.0f, std::floor(Width - Right), Height);
    DrawBar(0.0f, 0.0f, Place.m_X, Height);

    const CbOETF Constants;
    memcpy(m_Constants->GetMemory(FrameSlot), &Constants, sizeof(Constants));

    const bool ConvertsGamut = Settings.m_DisplayMap.m_GamutStep == gx::DisplayStep::InOetfPass;
    const uint32_t Index = static_cast<uint32_t>(Settings.m_Output) * 2 + (ConvertsGamut ? 1 : 0);
    const ScreenProgram& Program = Settings.m_bCalibrates ? m_Copy : m_Programs[Index];

    const rhi::RefPtr<rhi::DescriptorSet> Set = Program.CreateSet();
    Set->SetTexture(Settings.m_bCalibrates ? "texSrc" : "tex_Color", Picture.m_View,
                    gx::GxCentral::GetInstance().GetSampler(PassSampler::LinearClamp));
    Set->SetConstants("CbOETF", Device.CreateConstantBufferView(*m_Constants, FrameSlot));

    gx::SetViewport(Commands, Place.m_X, Place.m_Y, Place.m_Width, Place.m_Height);
    Program.Draw(Commands, *Set, Effects.GetTriangle());
    Commands.EndRenderPass();
    Commands.EndEvent();
}

} // namespace tp::rs
