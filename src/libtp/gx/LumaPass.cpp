#include "libtp/gx/LumaPass.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <DirectXPackedVector.h>

#include "libtp/gx/GxCentral.h"
#include "libtp/gx/PfxSystem.h"

namespace tp::gx
{

static constexpr uint32_t kSmallSize = 256;
static constexpr uint32_t kPlaceCount = 64; // on a side
static constexpr uint32_t kReduction = 4;   // pfx_luma_average_p takes 4 x 4 samples

CbLumaMeasure LumaPass::MakeConstants(const LuminanceMeasure& Measure) noexcept
{
    static constexpr float kLeastArea = 0.001f;
    static constexpr float kGreatestWeight = 1000.0f;

    CbLumaMeasure Result;
    Result.m_Center[0] = std::clamp(Measure.m_Center[0], 0.0f, 1.0f);
    Result.m_Center[1] = std::clamp(Measure.m_Center[1], 0.0f, 1.0f);
    Result.m_Area = std::clamp(Measure.m_Area, kLeastArea, 1.0f);
    Result.m_CenterWeight = std::clamp(Measure.m_CenterWeight, 1.0f, kGreatestWeight);

    return Result;
}

bool LumaPass::Initialize(PfxSystem& Owner)
{
    static constexpr auto kFormat = static_cast<rhi::Format>(23); // R16_FLOAT

    rhi::Device& Device = Owner.GetDevice();
    bool IsComplete = Owner.CreateProgram(m_Copy, "copy_buffer_p.shbin") && Owner.CreateProgram(m_Measure, "pfx_luma_measure_p.shbin") &&
                      Owner.CreateProgram(m_Average, "pfx_luma_average_p.shbin") && m_Constants.Initialize(Device) &&
                      m_Small.Initialize(Device, "luma_small", kPictureFormat, kSmallSize, kSmallSize) &&
                      m_Places.Initialize(Device, "luma_places", kFormat, kPlaceCount, kPlaceCount);

    uint32_t Size = kPlaceCount;

    for (PictureTarget& Mean : m_Means)
    {
        Size /= kReduction;
        IsComplete = IsComplete && Mean.Initialize(Device, "luma_mean", kFormat, Size, Size);
    }

    rhi::TextureDesc Desc;
    Desc.m_Flags = 0;
    Desc.m_Usage = rhi::TextureUsage::Readback;
    Desc.m_Format = kFormat;

    for (rhi::RefPtr<rhi::Texture>& Readback : m_Readback)
    {
        Readback = Device.CreateTexture("luma_readback_tex", Desc);
        IsComplete = IsComplete && Readback;
    }

    return IsComplete;
}

void LumaPass::Finalize(void)
{
    m_Copy = {};
    m_Measure = {};
    m_Average = {};
    m_Constants = {};
    m_Small = {};
    m_Places = {};
    m_Means = {};
    m_Readback = {};
    m_MeasuredFrames = 0;
    m_Luminance.reset();
}

void LumaPass::Reduce(PfxSystem& Owner, rhi::CommandList& Commands, const rs::ScreenProgram& Program, const char* TextureName,
                      const rhi::RefPtr<rhi::TextureView>& Source, const PictureTarget& Target,
                      const rhi::RefPtr<rhi::ConstantBufferView>& Constants)
{
    using PassSampler = MaterialPipelineInitializerBase::PassSampler;

    const rhi::RefPtr<rhi::DescriptorSet> Set = Program.CreateSet();
    Set->SetTexture(TextureName, Source, GxCentral::GetInstance().GetSampler(PassSampler::LinearClamp));

    if (Constants)
    {
        Set->SetConstants("CbLumaMeasure", Constants);
    }

    Owner.Draw(Commands, Target, Program, *Set);
}

void LumaPass::Execute(PfxSystem& Owner, rhi::CommandList& Commands)
{
    const LuminanceMeasure& Measure = Owner.GetSettings().m_Measure;
    const rhi::RefPtr<rhi::TextureView>& Picture = Owner.GetSources().m_MeasuredColor.m_View;

    if (!Measure.m_bEnabled || !Picture)
    {
        m_MeasuredFrames = 0;
        m_Luminance = 0.0f;
        return;
    }

    const uint32_t FrameSlot = Owner.GetFrameSlot();

    // The list that has filled this one last has been replayed by now. Retail looks at the other one, whose list may still be under way;
    // the exposure that belongs to what it finds is then the one of three frames ago (0x1407E8FAB, read), as it is here.
    if (m_MeasuredFrames >= kFramesInFlight)
    {
        DirectX::PackedVector::HALF Half = 0;
        memcpy(&Half, m_Readback[FrameSlot]->GetMemory(), sizeof(Half));
        const float Mean = DirectX::PackedVector::XMConvertHalfToFloat(Half);
        m_Luminance = std::isfinite(Mean) ? Mean : 0.0f;
    }
    else if (m_MeasuredFrames == 0)
    {
        m_Luminance.reset();
    }

    ++m_MeasuredFrames;

    Commands.BeginEvent(L"LumaPass");
    Reduce(Owner, Commands, m_Copy, "texSrc", Picture, m_Small);
    Reduce(Owner, Commands, m_Measure, "ColorMap", m_Small.m_View, m_Places, m_Constants.Write(FrameSlot, MakeConstants(Measure)));
    const PictureTarget* Source = &m_Places;

    for (const PictureTarget& Mean : m_Means)
    {
        Reduce(Owner, Commands, m_Average, "ColorMap", Source->m_View, Mean);
        Source = &Mean;
    }

    Commands.CopyTexture(*m_Readback[FrameSlot], *Source->m_Texture);
    Commands.ReadTexture(*m_Readback[FrameSlot]);
    Commands.EndEvent();
}

} // namespace tp::gx
