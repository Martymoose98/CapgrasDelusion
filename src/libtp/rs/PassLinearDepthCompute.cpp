#include "libtp/rs/PassLinearDepthCompute.h"

#include <algorithm>
#include <cstring>

namespace tp::rs
{

/** @brief The names and the layout are the shader's, by its reflection. */
struct CbLinearDepthCompute
{
    uint32_t m_BufferSize[2];
    float m_NearFarClip[2];
    float m_DepthMinMax[2]; // the shader does not read them
    float m_Padding[2];
};

bool PassLinearDepthCompute::Initialize(rhi::Device& Device, const res::ResourcePack& Shaders, bool MakesHalf)
{
    m_bMakesHalf = MakesHalf;
    m_Constants = Device.CreateBuffer({ rhi::BufferFlag_Constant, sizeof(CbLinearDepthCompute), kFramesInFlight });

    return m_Constants && m_Program.Initialize(Device, Shaders, MakesHalf ? "linear_depth_with_half_reso_c.shbin" : "linear_depth_c.shbin");
}

bool PassLinearDepthCompute::CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height)
{
    static constexpr auto kFormat = static_cast<rhi::Format>(10); // R32_FLOAT (inferred)

    m_Width = Width;
    m_Height = Height;

    return m_Target.Initialize(Device, "LinearDepth", kFormat, Width, Height) &&
           (!m_bMakesHalf || m_Half.Initialize(Device, "LinearDepthHalf", kFormat, std::max(Width / 2, 1u), std::max(Height / 2, 1u)));
}

void PassLinearDepthCompute::Record(rhi::CommandList& Commands, rhi::Device& Device, const rhi::RefPtr<rhi::TextureView>& Depth, float Near,
                                    float Far, uint32_t FrameSlot)
{
    const CbLinearDepthCompute Constants = { { m_Width, m_Height }, { Near, Far }, { 0.0f, 1.0f }, {} };
    memcpy(m_Constants->GetMemory(FrameSlot), &Constants, sizeof(Constants));

    const rhi::RefPtr<rhi::DescriptorSet> Set = m_Program.CreateSet();
    Set->SetConstants("CbLinearDepthCompute", Device.CreateConstantBufferView(*m_Constants, FrameSlot));
    Set->SetTexture("hardwareDepth", Depth);
    Set->SetOutput("linearDepth", m_Target.m_Output);

    if (m_bMakesHalf)
    {
        Set->SetOutput("linearDepthHalf", m_Half.m_Output);
    }

    Commands.BeginEvent(L"Linear Depth");
    m_Program.Dispatch(Commands, *Set, m_Width, m_Height);
    Commands.EndEvent();
}

} // namespace tp::rs
