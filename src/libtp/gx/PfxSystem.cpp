#include "libtp/gx/PfxSystem.h"

#include <algorithm>
#include <array>

#include "capgras/Log.h"
#include "libtp/gx/CopyPass.h"

namespace tp::gx
{

/** @brief Passes that a stage's settings switch on, or that always run, by the address of their Execute. */
struct UnbuiltPass
{
    uint64_t m_Address;
    const char* m_Name;
};

static constexpr UnbuiltPass kUnbuiltPasses[] = {
    { 0x1408F36E0, "tp::gx::VelocityPass" },
    { 0x1408F4130, "tp::gx::TaaPass" },
    { 0x1408F2A10, "tp::gx::LumaPass: the exposure cannot follow the picture" },
    { 0x1408FEF50, "tp::gx::KawaseBloomPass in the chain; the title has its own" },
    { 0x1408F4C00, "tp::gx::FxaaPass" },
};

bool PfxSystem::CreateProgram(rs::ScreenProgram& Program, const char* PixelShaderName, rhi::BlendMode Blend) const
{
    const bool IsResident = m_pShaders->Find(fnd::HashTextPtr(PixelShaderName)) == nullptr;

    rhi::PipelineDesc State;
    State.m_VertexShader = m_VertexShader;
    State.m_Blend = Blend;

    return m_VertexShader && Program.Initialize(*m_pDevice, IsResident ? *m_pResidentShaders : *m_pShaders, PixelShaderName, State);
}

bool PfxSystem::Initialize(rhi::Device& Device, const res::ResourcePack& Shaders, const res::ResourcePack& ResidentShaders)
{
    m_pDevice = &Device;
    m_pShaders = &Shaders;
    m_pResidentShaders = &ResidentShaders;
    m_VertexShader = rs::FindShader(Shaders, "pfx_vv.shbin");
    m_Copy = std::make_unique<CopyPass>();
    m_Chain.clear();
    m_Chain.push_back(std::make_unique<DisplayMapPass>());

    for (const UnbuiltPass& Pass : kUnbuiltPasses)
    {
        capgras::NotBuilt(Pass.m_Address, Pass.m_Name);
    }

    return m_Triangle.Initialize(Device) && m_Copy->Initialize(*this) &&
           std::all_of(m_Chain.begin(), m_Chain.end(), [this](const auto& Pass) { return Pass->Initialize(*this); });
}

void PfxSystem::Finalize(void)
{
    *this = PfxSystem();
}

void PfxSystem::Render(rhi::CommandList& Commands, const Inputs& Sources, const PictureTarget& Output, uint32_t FrameSlot)
{
    m_pOutput = &Output;
    m_FrameSlot = FrameSlot;

    if (!m_Settings.m_bEnabled)
    {
        m_Copy->SetInput(0, &Sources.m_Color);
        m_Copy->Execute(*this, Commands);
        m_pOutput = nullptr;

        return;
    }

    std::array<const PictureTarget*, static_cast<size_t>(PfxSlot::Count)> Slots = {};
    const auto SetSlot = [&Slots](PfxSlot Slot, const PictureTarget* Picture) { Slots[static_cast<size_t>(Slot)] = Picture; };
    SetSlot(PfxSlot::Color, &Sources.m_Color);
    SetSlot(PfxSlot::Depth, Sources.m_Depth.m_View ? &Sources.m_Depth : nullptr);
    SetSlot(PfxSlot::Velocity, Sources.m_Velocity.m_View ? &Sources.m_Velocity : nullptr);
    SetSlot(PfxSlot::LinearDepth, Sources.m_LinearDepth.m_View ? &Sources.m_LinearDepth : nullptr);

    for (const std::unique_ptr<IPfxPass>& Pass : m_Chain)
    {
        if (!Pass->IsEnabled(*this))
        {
            continue;
        }

        for (uint32_t Index = 0; Index < Pass->GetInputCount(); ++Index)
        {
            Pass->SetInput(Index, Slots[static_cast<size_t>(Pass->GetInputSlot(Index))]);
        }

        if (!Pass->AllocateOutputs(*this))
        {
            continue; // ours: retail does not look at the answer
        }

        Pass->Execute(*this, Commands);

        for (uint32_t Index = 0; Index < Pass->GetOutputCount(); ++Index)
        {
            SetSlot(Pass->GetOutputSlot(Index), Pass->GetOutput(Index));
        }

        Pass->ReleaseOutputs(*this);
    }

    m_pOutput = nullptr;
}

} // namespace tp::gx
