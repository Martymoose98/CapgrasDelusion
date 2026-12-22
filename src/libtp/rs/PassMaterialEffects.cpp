#include "libtp/rs/PassMaterialEffects.h"

#include <algorithm>

#include "libtp/gx/GxCentral.h"

namespace tp::rs
{

using PassSampler = gx::MaterialPipelineInitializerBase::PassSampler;

/** @brief How far a mesh is along the view: retail multiplies the way from the camera with the camera's z axis, which points back. */
static float GetDepthKey(const gx::SceneMesh& Mesh, const K_MATH::CMatrix& View) noexcept
{
    return K_MATH::Transform(View, Mesh.GetPlace()).m_Z;
}

MaterialEffectMeshes MaterialEffectMeshes::Make(std::span<const gx::SceneMesh* const> Meshes, const K_MATH::CMatrix& View)
{
    MaterialEffectMeshes Result;

    for (const gx::SceneMesh* Mesh : Meshes)
    {
        const gx::MeshTraits& Traits = Mesh->GetTraits();

        if (Traits.m_bIsTransparent)
        {
            (Traits.m_bWritesDepth ? Result.m_TransparentDepthOut : Result.m_Transparent).push_back(Mesh);
        }

        if (Traits.m_bDistorts)
        {
            (Traits.m_bWritesDepth ? Result.m_DistortingDepthOut : Result.m_Distorting).push_back(Mesh);
        }
    }

    const auto IsSingle = [](const gx::SceneMesh* Mesh) { return Mesh->GetKind() != gx::SceneMesh::Kind::Instanced; };
    const auto IsFarther = [&View](const gx::SceneMesh* Left, const gx::SceneMesh* Right)
    { return GetDepthKey(*Left, View) < GetDepthKey(*Right, View); };

    // Retail's sort does not keep the order of those that are equally far; ours does.
    for (List* One : { &Result.m_Transparent, &Result.m_TransparentDepthOut, &Result.m_Distorting })
    {
        const auto SingleEnd = std::stable_partition(One->begin(), One->end(), IsSingle);
        std::stable_sort(One->begin(), SingleEnd, IsFarther);
    }

    std::stable_partition(Result.m_DistortingDepthOut.begin(), Result.m_DistortingDepthOut.end(), IsSingle);

    return Result;
}

static void DrawPass(rhi::CommandList& Commands, const MaterialEffectInputs& Sources, std::span<const gx::SceneMesh* const> Meshes,
                     MaterialPass Pass, const gx::PassBindings& Bindings, const wchar_t* Marker)
{
    if (Meshes.empty())
    {
        return;
    }

    gx::MeshPassContext Context = Sources.m_Context;
    Context.m_Pass = static_cast<uint32_t>(Pass);
    Context.m_pBindings = &Bindings;

    Commands.BeginEvent(Marker);
    Commands.BeginRenderPass(*Sources.m_pTarget);
    Commands.SetViewports({ &Sources.m_Viewport, 1 });
    Commands.SetScissorRects({ &Sources.m_Scissor, 1 });

    for (const gx::SceneMesh* Mesh : Meshes)
    {
        Mesh->Draw(Commands, Context);
    }

    Commands.EndRenderPass();
    Commands.EndEvent();
}

void PassTransparent::Record(rhi::CommandList& Commands, const MaterialEffectInputs& Sources,
                             std::span<const gx::SceneMesh* const> Meshes)
{
    DrawPass(Commands, Sources, Meshes, MaterialPass::Transparent, *Sources.m_pBindings, L"Transparent");
}

void PassDistortionTransparent::Record(rhi::CommandList& Commands, const MaterialEffectInputs& Sources,
                                       std::span<const gx::SceneMesh* const> Meshes)
{
    DrawPass(Commands, Sources, Meshes, MaterialPass::DistortionTransparent, *Sources.m_pBindings, L"DistortionTransparent");
}

bool PassDistortion::Initialize(gx::PfxSystem& Effects)
{
    return Effects.CreateProgram(m_Copy, "copy_buffer_p.shbin");
}

bool PassDistortion::CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height)
{
    static constexpr auto kFormat = static_cast<rhi::Format>(13); // 0x1407EC6D0 (read)

    return m_CopyTarget.Initialize(Device, "DistortionCopy", kFormat, Width, Height);
}

void PassDistortion::Record(rhi::CommandList& Commands, gx::PfxSystem& Effects, const MaterialEffectInputs& Sources,
                            std::span<const gx::SceneMesh* const> Meshes, const rhi::RefPtr<rhi::TextureView>& Light)
{
    if (Meshes.empty())
    {
        return;
    }

    gx::PassBindings Bindings = *Sources.m_pBindings;
    Bindings.AddTexture("texSceneColor", CopyLight(Commands, Effects, Light), PassSampler::LinearClamp);
    DrawPass(Commands, Sources, Meshes, MaterialPass::Distortion, Bindings, L"Distortion");
}

const rhi::RefPtr<rhi::TextureView>& PassDistortion::CopyLight(rhi::CommandList& Commands, gx::PfxSystem& Effects,
                                                               const rhi::RefPtr<rhi::TextureView>& Light)
{
    const rhi::RefPtr<rhi::DescriptorSet> Set = m_Copy.CreateSet();
    Set->SetTexture("texSrc", Light, gx::GxCentral::GetInstance().GetSampler(PassSampler::LinearClamp));

    Commands.BeginEvent(L"CopyForDistortion");
    m_CopyTarget.Begin(Commands);
    m_Copy.Draw(Commands, *Set, Effects.GetTriangle());
    Commands.EndRenderPass();
    Commands.EndEvent();

    return m_CopyTarget.m_View;
}

} // namespace tp::rs
