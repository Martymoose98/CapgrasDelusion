#include "libtp/gx/PfxSystem.h"

#include <algorithm>
#include <array>

#include "capgras/Log.h"
#include "libtp/gx/BrightnessPass.h"
#include "libtp/gx/ColorFilterPass.h"
#include "libtp/gx/CopyPass.h"
#include "libtp/gx/DepthUpsamplePass.h"
#include "libtp/gx/DiffusionFilterPass.h"
#include "libtp/gx/FeedbackBlurPass.h"
#include "libtp/gx/FxaaPass.h"
#include "libtp/gx/HeatShimmerPass.h"
#include "libtp/gx/KawaseBloomPass.h"
#include "libtp/gx/LightShaftPass.h"
#include "libtp/gx/LightStreakPass.h"
#include "libtp/gx/TaaPass.h"
#include "libtp/gx/VelocityPass.h"

namespace tp::gx
{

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

    auto Luma = std::make_unique<LumaPass>();
    m_pLuma = Luma.get();

    m_Chain.clear();
    m_Chain.push_back(std::make_unique<DepthUpsamplePass>());
    m_Chain.push_back(std::make_unique<VelocityPass>());
    m_Chain.push_back(std::make_unique<TaaPass>());
    m_Chain.push_back(std::make_unique<DiffusionFilterPass>());
    m_Chain.push_back(std::make_unique<HeatShimmerPass>());
    m_Chain.push_back(std::move(Luma));
    m_Chain.push_back(std::make_unique<BrightnessPass>());
    m_Chain.push_back(std::make_unique<KawaseBloomPass>());
    m_Chain.push_back(std::make_unique<LightStreakPass>());
    m_Chain.push_back(std::make_unique<LightShaftPass>());
    m_Chain.push_back(std::make_unique<ColorFilterPass>());
    m_Chain.push_back(std::make_unique<FeedbackBlurPass>());
    m_Chain.push_back(std::make_unique<FxaaPass>());
    m_Chain.push_back(std::make_unique<DisplayMapPass>());

    return m_Triangle.Initialize(Device) && m_Copy->Initialize(*this) && m_Dof.Initialize(*this) &&
           std::all_of(m_Chain.begin(), m_Chain.end(), [this](const auto& Pass) { return Pass->Initialize(*this); });
}

void PfxSystem::Finalize(void)
{
    *this = PfxSystem();
}

BorrowedTarget PfxSystem::Borrow(rhi::Format Format, float Scale)
{
    const auto GetSize = [Scale](uint32_t Size) { return std::max(static_cast<uint32_t>(static_cast<float>(Size) * Scale), 1u); };
    const uint32_t Width = GetSize(m_PoolWidth);
    const uint32_t Height = GetSize(m_PoolHeight);

    const auto Free = std::find_if(m_Pool.begin(), m_Pool.end(),
                                   [&](const PooledTarget& Entry)
                                   {
                                       return Entry.m_Format == Format && Entry.m_Target->m_Width == Width &&
                                              Entry.m_Target->m_Height == Height && Entry.m_Target.use_count() == 1;
                                   });

    if (Free != m_Pool.end())
    {
        return Free->m_Target;
    }

    auto Target = std::make_shared<PictureTarget>();

    if (!Target->Initialize(*m_pDevice, "pfx_borrowed", Format, Width, Height))
    {
        return nullptr;
    }

    m_Pool.push_back({ Format, Target });

    return Target;
}

void PfxSystem::Draw(rhi::CommandList& Commands, const PictureTarget& Target, const rs::ScreenProgram& Program,
                     const rhi::DescriptorSet& Set) const
{
    Target.Begin(Commands);
    Program.Draw(Commands, Set, m_Triangle);
    Commands.EndRenderPass();
}

void PfxSystem::SetPoolSize(const PictureTarget& Picture)
{
    if (m_PoolWidth != Picture.m_Width || m_PoolHeight != Picture.m_Height)
    {
        m_Pool.clear();
        m_PoolWidth = Picture.m_Width;
        m_PoolHeight = Picture.m_Height;
    }
}

void PfxSystem::RenderDepthOfField(rhi::CommandList& Commands, const DofPass::Inputs& Sources, uint32_t FrameSlot)
{
    if (!DofPass::IsEnabled(*this, Sources))
    {
        return;
    }

    SetPoolSize(Sources.m_Color);
    m_Dof.Execute(*this, Commands, Sources, FrameSlot);
}

void PfxSystem::Render(rhi::CommandList& Commands, const Inputs& Sources, const PictureTarget& Output, uint32_t FrameSlot)
{
    SetPoolSize(Sources.m_Color);
    m_pSources = &Sources;
    m_pOutput = &Output;
    m_FrameSlot = FrameSlot;

    if (m_Settings.m_bEnabled)
    {
        RenderChain(Commands);
    }
    else
    {
        m_Copy->SetInput(0, &Sources.m_Color);
        m_Copy->Execute(*this, Commands);
    }

    m_PreviousSettings = m_Settings;
    m_pSources = nullptr;
    m_pOutput = nullptr;
}

void PfxSystem::RenderChain(rhi::CommandList& Commands)
{
    std::array<BorrowedTarget, static_cast<size_t>(PfxSlot::Count)> Slots;
    const auto GetSlot = [&Slots](PfxSlot Slot) -> BorrowedTarget& { return Slots[static_cast<size_t>(Slot)]; };

    // The sources belong to somebody else: nobody counts who holds them.
    const auto SetSource = [&GetSlot](PfxSlot Slot, const PictureTarget& Source)
    { GetSlot(Slot) = Source.m_View ? BorrowedTarget(std::shared_ptr<void>(), &Source) : nullptr; };

    SetSource(PfxSlot::Color, m_pSources->m_Color);
    SetSource(PfxSlot::Depth, m_pSources->m_Depth);
    SetSource(PfxSlot::Velocity, m_pSources->m_Velocity);
    SetSource(PfxSlot::LinearDepth, m_pSources->m_LinearDepth);

    if (m_Settings.m_Bloom.m_Kind == BloomKind::Bloom)
    {
        capgras::NotBuilt(0x1408F85B0, "tp::gx::BloomPass");
    }

    for (const std::unique_ptr<IPfxPass>& Pass : m_Chain)
    {
        if (!Pass->IsEnabled(*this))
        {
            continue;
        }

        for (uint32_t Index = 0; Index < Pass->GetInputCount(); ++Index)
        {
            const PfxSlot Slot = Pass->GetInputSlot(Index);

            if (Slot == PfxSlot::ColorBeforeBloom && !GetSlot(Slot))
            {
                GetSlot(Slot) = GetSlot(PfxSlot::Color);
            }

            Pass->SetInput(Index, GetSlot(Slot).get());
        }

        if (!Pass->AllocateOutputs(*this))
        {
            continue; // ours: retail does not look at the answer
        }

        Pass->Execute(*this, Commands);

        for (uint32_t Index = 0; Index < Pass->GetOutputCount(); ++Index)
        {
            GetSlot(Pass->GetOutputSlot(Index)) = Pass->GetOutput(Index);
        }

        Pass->ReleaseOutputs(*this);
    }
}

} // namespace tp::gx
