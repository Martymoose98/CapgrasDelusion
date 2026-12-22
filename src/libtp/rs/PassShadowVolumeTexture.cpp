#include "libtp/rs/PassShadowVolumeTexture.h"

#include <algorithm>
#include <iterator>

#include "libtp/gx/GxCentral.h"
#include "libtp/gx/KeptShare.h"

namespace tp::rs
{

bool PassShadowVolumeTexture::Volume::Initialize(rhi::Device& Device)
{
    static constexpr auto kFormat = static_cast<rhi::Format>(37); // R8_UNORM

    rhi::TextureDesc Desc;
    Desc.m_Type = rhi::TextureType::Texture3D;
    Desc.m_Flags = rhi::TextureFlag_ShaderResource | rhi::TextureFlag_UnorderedAccess;
    Desc.m_Width = kWidth;
    Desc.m_Height = kHeight;
    Desc.m_DepthOrArraySize = kDepth;
    Desc.m_Format = kFormat;
    const rhi::RefPtr<rhi::Texture> Texture = Device.CreateTexture("compute_rw_tex_3d", Desc);

    if (!Texture)
    {
        return false;
    }

    m_Output = Device.CreateUnorderedAccessView(*Texture);
    m_View = Device.CreateTextureView(*Texture);

    return m_Output && m_View;
}

bool PassShadowVolumeTexture::Initialize(rhi::Device& Device, const res::ResourcePack& ResidentShaders)
{
    return m_Generate.Initialize(Device, ResidentShaders, "shadow_volume_generate_c.shbin") &&
           m_Blur.Initialize(Device, ResidentShaders, "shadow_volume_blur_c.shbin") && m_Generated.Initialize(Device) &&
           m_Kept.Initialize(Device) && m_Constants.Initialize(Device) && m_NoShadow.Initialize(Device);
}

void PassShadowVolumeTexture::Dispatch(rhi::CommandList& Commands, const ComputeProgram& Program, const rhi::DescriptorSet& Set)
{
    static constexpr uint32_t kGroupSize = 8;
    static constexpr auto GetGroupCount = [](uint32_t Cells) { return (Cells + kGroupSize - 1) / kGroupSize; };

    Commands.SetPipelineState(*Program.m_State);
    Commands.SetDescriptorSet(Set);
    Commands.Dispatch(GetGroupCount(kWidth), GetGroupCount(kHeight), GetGroupCount(kDepth));
    Commands.ResetDescriptorSet(Set);
}

void PassShadowVolumeTexture::Record(rhi::CommandList& Commands, const rhi::RefPtr<rhi::ConstantBufferView>& SceneView,
                                     const SystemCbScene& Scene, const SunShadowViews& Shadow, uint32_t FrameSlot)
{
    using PassSampler = gx::MaterialPipelineInitializerBase::PassSampler;

    static constexpr float kTemporalRate = 0.85f; // 0x14151E320 (read)
    static constexpr const char* kMapNames[] = { "texShadow0", "texShadow1", "texShadow2", "texShadow3" };
    static_assert(std::size(kMapNames) == kMaxCascades);

    CbShadowVolumeTexture Constants;
    Constants.m_Resolution[0] = kWidth;
    Constants.m_Resolution[1] = kHeight;
    Constants.m_Resolution[2] = kDepth;
    std::transform(std::begin(Constants.m_Resolution), std::end(Constants.m_Resolution), Constants.m_InverseResolution,
                   [](uint32_t Size) { return 1.0f / static_cast<float>(Size); });
    Constants.m_TemporalRate = m_bHasHistory ? gx::GetKeptShare(kTemporalRate, Scene.m_DeltaTime) : 0.0f;
    std::copy(std::begin(Scene.m_FrustumCorner), std::end(Scene.m_FrustumCorner), Constants.m_FrustumCorner);
    std::copy(std::begin(Scene.m_FrustumCorner), std::end(Scene.m_FrustumCorner), Constants.m_PreviousFrustumCorner);
    Constants.m_NearDistance = Constants.m_PreviousNearDistance = kNearDistance;
    Constants.m_FarDistance = Constants.m_PreviousFarDistance = kFarDistance;
    m_ConstantView = m_Constants.Write(FrameSlot, Constants);
    m_bHasHistory = true;

    const rhi::RefPtr<rhi::Sampler> Sampler = gx::GxCentral::GetInstance().GetSampler(PassSampler::ReverseShadow);
    const rhi::RefPtr<rhi::DescriptorSet> Generate = m_Generate.CreateSet();
    Generate->SetConstants("CbShadowVolumeTexture", m_ConstantView);
    Generate->SetConstants("SystemCbScene", SceneView);
    Generate->SetConstants("CbShadow", Shadow.m_Constants ? Shadow.m_Constants : m_NoShadow.Write(FrameSlot, {}));
    Generate->SetOutput("rwtexShadowVolume", m_Generated.m_Output);

    for (uint32_t Index = 0; Index < kMaxCascades; ++Index)
    {
        Generate->SetTexture(kMapNames[Index], Shadow.m_Maps[Index], Sampler);
    }

    // Each cell becomes the sum of the 125 round it through 126, and then mixes with what it was.
    const rhi::RefPtr<rhi::DescriptorSet> Blur = m_Blur.CreateSet();
    Blur->SetConstants("CbShadowVolumeTexture", m_ConstantView);
    Blur->SetOutput("srcTexShadowVolume", m_Generated.m_Output);
    Blur->SetOutput("dstTexShadowVolume", m_Kept.m_Output);

    Commands.BeginEvent(L"Shadow Volume Texture");
    Dispatch(Commands, m_Generate, *Generate);
    Dispatch(Commands, m_Blur, *Blur);
    Commands.EndEvent();
}

} // namespace tp::rs
