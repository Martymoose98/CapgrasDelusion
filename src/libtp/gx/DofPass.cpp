#include "libtp/gx/DofPass.h"

#include <cmath>
#include <iterator>

#include "libtp/gx/GxCentral.h"
#include "libtp/gx/PfxSystem.h"

namespace tp::gx
{

using PassSampler = MaterialPipelineInitializerBase::PassSampler;

static constexpr auto kDepthFormat = static_cast<rhi::Format>(10); // R32_FLOAT
static constexpr float kHalf = 0.5f;
static constexpr float kQuarter = 0.25f;

CbDofGauss DofPass::MakeGauss(float Deviation) noexcept
{
    static constexpr float kMiddle = 0.5f; // a sample lies between two pixels

    CbDofGauss Result;
    float Sum = 0.0f;

    for (uint32_t Pair = 0; Pair < CbDofGauss::kPairCount; ++Pair)
    {
        const float Distance = static_cast<float>(Pair) + kMiddle;
        const float Weight = std::exp(Distance * Distance * -0.5f / (Deviation * Deviation));
        Result.m_Weights[Pair] = Weight;
        Sum += 2.0f * Weight;
    }

    for (float& Weight : Result.m_Weights)
    {
        Weight /= Sum;
    }

    return Result;
}

CbDofDisk DofPass::MakeDisk(uint32_t Width, uint32_t Height) noexcept
{
    /** @brief Some samples that lie symmetrically have the same weight. */
    struct DiskSample
    {
        float m_X; // pixels
        float m_Y;
        float m_Weight;
    };

    // The places are those at 0x14152AE30, the weights those in the code (read). Two rings: 1.5 and about 3.6 pixels.
    static constexpr float kInner = 1.5f;
    static constexpr float kCorner = 0.5f;
    static constexpr float kOuter = 3.428571f;
    static constexpr float kOuterCorner = 3.166667f;
    static constexpr float kSteepX = 1.401198f;
    static constexpr float kSteepY = 3.378805f;
    static constexpr float kMiddleWeight = 0.017485f;
    static constexpr float kInnerWeight = 0.034969f;
    static constexpr float kCornerWeight = 0.069938f;
    static constexpr float kOuterWeight = 0.030598f;
    static constexpr float kOuterCornerWeight = 0.016114f;
    static constexpr float kSteepWeight = 0.047005f;
    static constexpr DiskSample kSamples[] = {
        { 0.0f, 0.0f, kMiddleWeight },
        { -kInner, 0.0f, kInnerWeight },
        { kInner, 0.0f, kInnerWeight },
        { 0.0f, -kInner, kInnerWeight },
        { 0.0f, kInner, kInnerWeight },
        { -kCorner, -kCorner, kCornerWeight },
        { kCorner, -kCorner, kCornerWeight },
        { -kCorner, kCorner, kCornerWeight },
        { kCorner, kCorner, kCornerWeight },
        { -kOuter, 0.0f, kOuterWeight },
        { kOuter, 0.0f, kOuterWeight },
        { 0.0f, -kOuter, kOuterWeight },
        { 0.0f, kOuter, kOuterWeight },
        { -kOuterCorner, -kOuterCorner, kOuterCornerWeight },
        { kOuterCorner, -kOuterCorner, kOuterCornerWeight },
        { -kOuterCorner, kOuterCorner, kOuterCornerWeight },
        { kOuterCorner, kOuterCorner, kOuterCornerWeight },
        { -kSteepX, -kSteepY, kSteepWeight },
        { kSteepX, -kSteepY, kSteepWeight },
        { kSteepY, -kSteepX, kSteepWeight },
        { kSteepY, kSteepX, kSteepWeight },
        { kSteepX, kSteepY, kSteepWeight },
        { -kSteepX, kSteepY, kSteepWeight },
        { -kSteepY, kSteepX, kSteepWeight },
        { -kSteepY, -kSteepX, kSteepWeight },
    };
    static_assert(std::size(kSamples) == CbDofDisk::kSampleCount);

    CbDofDisk Result;

    for (uint32_t Index = 0; Index < CbDofDisk::kSampleCount; ++Index)
    {
        Result.m_Samples[Index][0] = kSamples[Index].m_X / static_cast<float>(Width);
        Result.m_Samples[Index][1] = kSamples[Index].m_Y / static_cast<float>(Height);
        Result.m_Samples[Index][2] = kSamples[Index].m_Weight;
    }

    return Result;
}

bool DofPass::Initialize(PfxSystem& Owner)
{
    rhi::Device& Device = Owner.GetDevice();

    return Owner.CreateProgram(m_StretchColor, "copy_buffer_edge_p.shbin") &&
           Owner.CreateProgram(m_StretchDepth, "copy_buffer_edge_p.shbin") && Owner.CreateProgram(m_Split, "pfx_dof_blur_point_p.shbin") &&
           Owner.CreateProgram(m_Reduce, "pfx_dof_downsample_p.shbin") && Owner.CreateProgram(m_GaussX, "pfx_dof_blur_x_p.shbin") &&
           Owner.CreateProgram(m_GaussY, "pfx_dof_blur_y_p.shbin") && Owner.CreateProgram(m_Disk, "pfx_dof_disk_blur_p.shbin") &&
           Owner.CreateProgram(m_CompositeBoth, "pfx_dof_blur_composite_p.shbin") &&
           Owner.CreateProgram(m_CompositeFront, "pfx_dof_blur_composite_front_p.shbin") &&
           Owner.CreateProgram(m_CompositeBack, "pfx_dof_blur_composite_back_p.shbin") &&
           Owner.CreateProgram(m_Enlarge, "pfx_composite_blur_copy_p.shbin") &&
           Owner.CreateProgram(m_CopyBack, "copy_buffer_scale_p.shbin") && m_Constants.Initialize(Device) &&
           m_GaussConstants.Initialize(Device) && m_DiskConstants.Initialize(Device);
}

bool DofPass::IsEnabled(const PfxSystem& Owner, const Inputs& Sources) noexcept
{
    return Sources.m_Depth && Owner.GetSettings().m_Dof.m_bEnabled != 0;
}

bool DofPass::Frame::Borrow(PfxSystem& Owner)
{
    m_Color = Owner.Borrow(kPictureFormat);
    m_Depth = Owner.Borrow(kDepthFormat);
    m_Spare = Owner.Borrow(kPictureFormat, kQuarter);
    m_Result = Owner.Borrow(kPictureFormat);
    bool IsComplete = m_Color && m_Depth && m_Spare && m_Result;

    for (uint32_t Side = 0; Side < std::size(m_Half); ++Side)
    {
        m_Half[Side] = Owner.Borrow(kPictureFormat, kHalf);
        m_Quarter[Side] = Owner.Borrow(kPictureFormat, kQuarter);
        IsComplete = IsComplete && m_Half[Side] && m_Quarter[Side];
    }

    return IsComplete;
}

/** @brief One draw into two pictures of the same size. */
static void DrawIntoBoth(const PfxSystem& Owner, rhi::CommandList& Commands, const BorrowedTarget (&Into)[2],
                         const rs::ScreenProgram& Program, const rhi::DescriptorSet& Set)
{
    const rhi::RefPtr<rhi::RenderTargetView> Views[] = { Into[0]->m_Lump->GetTargets()[0], Into[1]->m_Lump->GetTargets()[0] };
    const auto Both = rhi::RefPtr<rhi::DrawLump>::Adopt(new rhi::DrawLump(Views));

    Commands.BeginRenderPass(*Both);
    SetViewport(Commands, 0.0f, 0.0f, static_cast<float>(Into[0]->m_Width), static_cast<float>(Into[0]->m_Height));
    Program.Draw(Commands, Set, Owner.GetTriangle());
    Commands.EndRenderPass();
}

/**
 * @brief The picture in two, at half the size and then at a quarter: what is behind the focus, and what is before it. Every pixel stands for
 * four, and a single one that is much brighter than the others counts no more than the second brightest.
 *
 * The four colours are not those of the four depths but the ones a pixel further right and down: pfx_dof_blur_point_p looks for the
 * colours from the corner between the pixels on, where its sampler takes the later one, and for the depths round that corner. So it is
 * in retail.
 */
void DofPass::Split(const PfxSystem& Owner, rhi::CommandList& Commands, const Inputs& Sources, const Frame& Pictures) const
{
    const GxCentral& Central = GxCentral::GetInstance();
    const rhi::RefPtr<rhi::Sampler> Linear = Central.GetSampler(PassSampler::LinearClamp);
    const rhi::RefPtr<rhi::Sampler> Point = Central.GetSampler(PassSampler::PointClamp);

    const auto Stretch =
        [&](const wchar_t* Event, const rs::ScreenProgram& Program, const rhi::RefPtr<rhi::TextureView>& From, const PictureTarget& Into)
    {
        const rhi::RefPtr<rhi::DescriptorSet> Set = Program.CreateSet();
        Set->SetTexture("texSrc", From, Linear);
        Set->SetConstants("CbDynamicResolution", Sources.m_Resolution);

        Commands.BeginEvent(Event);
        Owner.Draw(Commands, Into, Program, *Set);
        Commands.EndEvent();
    };

    Stretch(L"ColorEdgeExtend", m_StretchColor, Sources.m_Color.m_View, *Pictures.m_Color);
    Stretch(L"DepthEdgeExtend", m_StretchDepth, Sources.m_Depth, *Pictures.m_Depth);

    const rhi::RefPtr<rhi::DescriptorSet> Set = m_Split.CreateSet();
    Set->SetConstants("CbDof", Pictures.m_Constants);
    Set->SetConstants("CbDynamicResolution", Sources.m_Resolution);
    Set->SetTexture("ColorMap", Pictures.m_Color->m_View, Point);
    Set->SetTexture("DepthMap", Pictures.m_Depth->m_View, Point);

    Commands.BeginEvent(L"CoC");
    DrawIntoBoth(Owner, Commands, Pictures.m_Half, m_Split, *Set);
    Commands.EndEvent();

    const rhi::RefPtr<rhi::DescriptorSet> ReduceSet = m_Reduce.CreateSet();
    ReduceSet->SetTexture("ColorMap0", Pictures.m_Half[0]->m_View, Linear);
    ReduceSet->SetTexture("ColorMap1", Pictures.m_Half[1]->m_View, Linear);

    Commands.BeginEvent(L"DownSample");
    DrawIntoBoth(Owner, Commands, Pictures.m_Quarter, m_Reduce, *ReduceSet);
    Commands.EndEvent();
}

void DofPass::Blur(const PfxSystem& Owner, rhi::CommandList& Commands, const Frame& Pictures, uint32_t Side) const
{
    const rhi::RefPtr<rhi::Sampler> Linear = GxCentral::GetInstance().GetSampler(PassSampler::LinearClamp);
    const PictureTarget& Quarter = *Pictures.m_Quarter[Side];

    const auto Draw = [&](const rs::ScreenProgram& Program, const char* ConstantsName, const PictureTarget& From, const PictureTarget& Into)
    {
        const rhi::RefPtr<rhi::DescriptorSet> Set = Program.CreateSet();
        Set->SetTexture("ColorMap", From.m_View, Linear);
        Set->SetConstants(ConstantsName, Pictures.m_BlurConstants);
        Owner.Draw(Commands, Into, Program, *Set);
    };

    const PictureTarget* Blurred = &Quarter;

    if (Owner.GetSettings().m_Dof.m_Kind == DofKind::Disk)
    {
        Draw(m_Disk, "CbBlur", Quarter, *Pictures.m_Spare);
        Blurred = Pictures.m_Spare.get();
    }
    else
    {
        Draw(m_GaussX, "CbGaussian", Quarter, *Pictures.m_Spare);
        Draw(m_GaussY, "CbGaussian", *Pictures.m_Spare, Quarter);
    }

    const rhi::RefPtr<rhi::DescriptorSet> Set = m_Enlarge.CreateSet();
    Set->SetTexture("colorMap0", Blurred->m_View, Linear);
    Owner.Draw(Commands, *Pictures.m_Half[Side], m_Enlarge, *Set);
}

void DofPass::Composite(const PfxSystem& Owner, rhi::CommandList& Commands, const Inputs& Sources, const Frame& Pictures) const
{
    const GxCentral& Central = GxCentral::GetInstance();
    const rhi::RefPtr<rhi::Sampler> Linear = Central.GetSampler(PassSampler::LinearClamp);
    const DofSides Sides = Owner.GetSettings().m_Dof.m_Sides;
    const rs::ScreenProgram& Program = Sides == DofSides::Front  ? m_CompositeFront
                                       : Sides == DofSides::Back ? m_CompositeBack
                                                                 : m_CompositeBoth;

    // A shader for one side does not know the other side's texture, which the set then leaves out.
    const rhi::RefPtr<rhi::DescriptorSet> Set = Program.CreateSet();
    Set->SetConstants("CbDof", Pictures.m_Constants);
    Set->SetConstants("CbDynamicResolution", Sources.m_Resolution);
    Set->SetTexture("BackColorMap", Pictures.m_Half[0]->m_View, Linear);
    Set->SetTexture("FrontColorMap", Pictures.m_Half[1]->m_View, Linear);
    Set->SetTexture("SceneColorMap", Pictures.m_Color->m_View, Central.GetSampler(PassSampler::PointClamp));
    Set->SetTexture("DepthMap", Pictures.m_Depth->m_View, Linear);

    const auto DrawScene =
        [&](const wchar_t* Event, const PictureTarget& Into, const rs::ScreenProgram& With, const rhi::DescriptorSet& From)
    {
        Commands.BeginEvent(Event);
        Commands.BeginRenderPass(*Into.m_Lump);
        Commands.SetViewports({ &Sources.m_Viewport, 1 });
        With.Draw(Commands, From, Owner.GetTriangle());
        Commands.EndRenderPass();
        Commands.EndEvent();
    };

    DrawScene(L"Composite", *Pictures.m_Result, Program, *Set);

    const rhi::RefPtr<rhi::DescriptorSet> CopySet = m_CopyBack.CreateSet();
    CopySet->SetTexture("texSrc", Pictures.m_Result->m_View, Linear);
    CopySet->SetConstants("CbDynamicResolution", Sources.m_Resolution);
    DrawScene(L"Copy", Sources.m_Color, m_CopyBack, *CopySet);
}

void DofPass::Execute(PfxSystem& Owner, rhi::CommandList& Commands, const Inputs& Sources, uint32_t FrameSlot)
{
    static constexpr uint32_t kBack = 0;
    static constexpr uint32_t kFront = 1;

    const DofSetting& Setting = Owner.GetSettings().m_Dof;
    const bool IsDisk = Setting.m_Kind == DofKind::Disk;
    Frame Pictures;

    if ((!IsDisk && Setting.m_Kind != DofKind::Gauss) || !Pictures.Borrow(Owner))
    {
        return; // ours: retail would copy a picture back that nobody has drawn
    }

    Pictures.m_Constants =
        m_Constants.Write(FrameSlot, { Setting.m_FocalDistance, Setting.m_FocalRange, Setting.m_FrontRange, Setting.m_BackRange,
                                       Sources.m_NearClip, Sources.m_FarClip, Setting.m_LuminanceLimit });

    // The disk is laid out in pixels of the whole picture, although it runs over the one at a quarter of its size: there it reaches one
    // pixel far. So it is in retail.
    Pictures.m_BlurConstants = IsDisk ? m_DiskConstants.Write(FrameSlot, MakeDisk(Sources.m_Color.m_Width, Sources.m_Color.m_Height))
                                      : m_GaussConstants.Write(FrameSlot, MakeGauss(Setting.m_Deviation));

    Commands.BeginEvent(L"DofPass");
    Split(Owner, Commands, Sources, Pictures);

    if (Setting.m_Sides != DofSides::Front)
    {
        Commands.BeginEvent(L"BackBlur");
        Blur(Owner, Commands, Pictures, kBack);
        Commands.EndEvent();
    }

    if (Setting.m_Sides != DofSides::Back)
    {
        Commands.BeginEvent(L"FrontBlur");
        Blur(Owner, Commands, Pictures, kFront);
        Commands.EndEvent();
    }

    Composite(Owner, Commands, Sources, Pictures);
    Commands.EndEvent();
}

} // namespace tp::gx
