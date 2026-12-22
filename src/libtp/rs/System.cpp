#include "libtp/rs/System.h"

#include <cmath>
#include <cstring>

#include "libtp/fwk/ResourceManager.h"

namespace tp::rs
{

bool System::Initialize(rhi::Device& Device)
{
    static constexpr uint8_t kNoProbes[kLightProbeSize] = {};

    m_pDevice = &Device;
    MaterialPSOInitializer::RegisterAll();

    m_SceneConstants = Device.CreateBuffer({ rhi::BufferFlag_Constant, sizeof(SystemCbScene), kFramesInFlight });
    const rhi::RefPtr<rhi::Buffer> Probes = Device.CreateBuffer({ rhi::BufferFlag_Constant, kLightProbeSize, 1, kNoProbes });

    if (!m_SceneConstants || !Probes)
    {
        return false;
    }

    for (uint32_t Slot = 0; Slot < kFramesInFlight; ++Slot)
    {
        m_SceneViews[Slot] = Device.CreateConstantBufferView(*m_SceneConstants, Slot);
    }

    m_LightProbe = Device.CreateConstantBufferView(*Probes, 0);

    fwk::ResourceManager& Resources = fwk::ResourceManager::GetInstance();
    m_ResidentShaders = Resources.Load("system/graphic/libtp/resident_shader");
    m_Shaders = Resources.Load("system/graphic/libtp/rs_shader");
    m_EffectShaders = Resources.Load(gx::PfxSystem::kShaderPackName);

    return true;
}

void System::Finalize(void)
{
    *this = System();
}

/** @brief 0x1407EB1C0 does this for all 39 (read). */
bool System::CreatePasses(void)
{
    const auto IsHere = [](const fnd::SharedHandle<res::ResourcePack>& Pack) { return Pack && Pack->IsReady(); };

    if (!m_bHasPasses && IsHere(m_ResidentShaders) && IsHere(m_Shaders) && IsHere(m_EffectShaders))
    {
        const std::array<const res::ResourcePack*, 2> EffectPacks = { m_EffectShaders.Get(), m_ResidentShaders.Get() };

        m_bHasPasses = m_LinearDepth.Initialize(*m_pDevice, *m_ResidentShaders) && m_GroupLighting.Initialize(*m_pDevice, *m_Shaders) &&
                       m_Effects.Initialize(*m_pDevice, EffectPacks) && m_Oetf.Initialize(*m_pDevice, EffectPacks);
    }

    return m_bHasPasses;
}

bool System::CreateTargets(uint32_t Width, uint32_t Height)
{
    // tp::rhi's formats as the G-buffer's pipelines name them, 0x1408A1800 (read).
    static constexpr uint32_t kFormats[kGBufferCount] = { 29, 28, 13, 41, 28 };
    static constexpr const char* kNames[kGBufferCount] = { "GBuffer0", "GBuffer1", "GBuffer2", "GBuffer3", "GBuffer4" };
    static constexpr uint32_t kDepthFormat = 49;

    std::array<rhi::RefPtr<rhi::RenderTargetView>, kGBufferCount> Targets;
    rhi::TextureDesc Desc;
    Desc.m_Width = Width;
    Desc.m_Height = Height;

    for (uint32_t Index = 0; Index < kGBufferCount; ++Index)
    {
        Desc.m_Flags = rhi::TextureFlag_ShaderResource | rhi::TextureFlag_RenderTarget;
        Desc.m_Format = static_cast<rhi::Format>(kFormats[Index]);
        const rhi::RefPtr<rhi::Texture> Target = m_pDevice->CreateTexture(kNames[Index], Desc);

        if (!Target)
        {
            return false;
        }

        Targets[Index] = m_pDevice->CreateRenderTargetView(*Target);
        m_GBufferViews[Index] = m_pDevice->CreateTextureView(*Target);
    }

    Desc.m_Flags = rhi::TextureFlag_ShaderResource | rhi::TextureFlag_DepthStencil;
    Desc.m_Format = static_cast<rhi::Format>(kDepthFormat);
    const rhi::RefPtr<rhi::Texture> Depth = m_pDevice->CreateTexture("Depth", Desc);

    if (!Depth)
    {
        return false;
    }

    const rhi::RefPtr<rhi::DepthStencilView> DepthTarget = m_pDevice->CreateDepthStencilView(*Depth);
    m_DepthView = m_pDevice->CreateTextureView(*Depth);
    m_NoTargets = rhi::RefPtr<rhi::DrawLump>::Adopt(new rhi::DrawLump({}));
    m_PreZLump = rhi::RefPtr<rhi::DrawLump>::Adopt(new rhi::DrawLump({}, DepthTarget));
    m_GBufferLump = rhi::RefPtr<rhi::DrawLump>::Adopt(new rhi::DrawLump(Targets, DepthTarget));
    m_Width = Width;
    m_Height = Height;

    return m_LinearDepth.CreateTargets(*m_pDevice, Width, Height) && m_GroupLighting.CreateTargets(*m_pDevice, Width, Height) &&
           m_PostProcess.CreateTargets(*m_pDevice, Width, Height);
}

void System::UpdateSystemBuffer(const SceneCamera& Camera, float Seconds, float DeltaSeconds, uint32_t FrameSlot)
{
    const float Aspect = static_cast<float>(m_Width) / static_cast<float>(m_Height);
    const K_MATH::CMatrix Projection = K_MATH::MakeProjection(Camera.m_VerticalFieldOfView, Aspect, Camera.m_Near, Camera.m_Far);
    const K_MATH::CMatrix InverseView = K_MATH::Inverse(Camera.m_View);
    const float HalfHeight = std::tan(Camera.m_VerticalFieldOfView / 2.0f);
    const bool IsFirst = m_Frame == 0;

    SystemCbScene& Scene = m_Scene;
    Scene.m_PreviousView = Scene.m_View;
    Scene.m_PreviousProjection = Scene.m_Projection;
    Scene.m_PreviousViewProjection = Scene.m_ViewProjection;
    Scene.m_PreviousInverseView = Scene.m_InverseView;
    Scene.m_PreviousInverseProjection = Scene.m_InverseProjection;
    Scene.m_PreviousInverseViewProjection = Scene.m_InverseViewProjection;

    Scene.m_View = Matrix3x4(Camera.m_View);
    Scene.m_Projection = Projection;
    Scene.m_ViewProjection = Projection * Camera.m_View;
    Scene.m_InverseView = Matrix3x4(InverseView);
    Scene.m_InverseProjection = K_MATH::InverseProjection(Projection);
    Scene.m_InverseViewProjection = InverseView * Scene.m_InverseProjection;

    if (IsFirst)
    {
        Scene.m_PreviousView = Scene.m_View;
        Scene.m_PreviousProjection = Scene.m_Projection;
        Scene.m_PreviousViewProjection = Scene.m_ViewProjection;
        Scene.m_PreviousInverseView = Scene.m_InverseView;
        Scene.m_PreviousInverseProjection = Scene.m_InverseProjection;
        Scene.m_PreviousInverseViewProjection = Scene.m_InverseViewProjection;
    }

    // From how the shaders use them: a place on the screen times the linear depth, which is 1 at the far plane. Retail's code is not read.
    Scene.m_UvToView[0] = HalfHeight * Aspect * Camera.m_Far;
    Scene.m_UvToView[1] = HalfHeight * Camera.m_Far;
    Scene.m_FrustumCorner[0] = HalfHeight * Aspect * Camera.m_Far;
    Scene.m_FrustumCorner[1] = HalfHeight * Camera.m_Far;
    Scene.m_FrustumCorner[2] = Camera.m_Far;
    Scene.m_NearClip = Camera.m_Near;
    Scene.m_FarClip = Camera.m_Far;
    Scene.m_CameraFov = Camera.m_VerticalFieldOfView;
    Scene.m_Time = Seconds;
    Scene.m_DeltaTime = DeltaSeconds;
    Scene.m_ScreenSize[0] = static_cast<float>(m_Width);
    Scene.m_ScreenSize[1] = static_cast<float>(m_Height);

    for (int Row = 0; Row < 3; ++Row)
    {
        Scene.m_CameraSide[Row] = InverseView.m_Rows[Row][0];
        Scene.m_CameraUp[Row] = InverseView.m_Rows[Row][1];
        Scene.m_CameraDirection[Row] = -InverseView.m_Rows[Row][2]; // the camera looks along -z
        Scene.m_CameraPosition[Row] = InverseView.m_Rows[Row][K_MATH::kTranslationColumn];
    }

    memcpy(m_SceneConstants->GetMemory(FrameSlot), &Scene, sizeof(Scene));
}

void System::DrawMeshes(rhi::CommandList& Commands, std::span<const gx::SceneMesh* const> Meshes, MaterialPass Pass,
                        uint32_t FrameSlot) const
{
    const gx::MeshPassContext Context = { static_cast<uint32_t>(Pass), FrameSlot, m_SceneViews[FrameSlot].Get(), m_LightProbe.Get() };

    for (const gx::SceneMesh* Mesh : Meshes)
    {
        Mesh->Draw(Commands, Context);
    }
}

bool System::Record(rhi::CommandList& Commands, std::span<const gx::SceneMesh* const> Meshes, std::span<const GroupLight> Lights, float Ev,
                    const SceneCamera& Camera, float Seconds, float DeltaSeconds, uint32_t Width, uint32_t Height)
{
    static constexpr float kNothing[4] = {};
    static constexpr float kFarDepth = 1.0f;

    if (Width == 0 || Height == 0 || !CreatePasses() || ((m_Width != Width || m_Height != Height) && !CreateTargets(Width, Height)))
    {
        return false;
    }

    const uint32_t FrameSlot = static_cast<uint32_t>(m_Frame % kFramesInFlight);
    const D3D11_VIEWPORT Viewport = { 0.0f, 0.0f, static_cast<float>(Width), static_cast<float>(Height), 0.0f, 1.0f };
    const D3D11_RECT Scissor = { 0, 0, static_cast<LONG>(Width), static_cast<LONG>(Height) };

    UpdateSystemBuffer(Camera, Seconds, DeltaSeconds, FrameSlot);
    m_FrameSlot = FrameSlot;
    ++m_Frame;

    Commands.BeginEvent(L"ClearPass");
    Commands.ClearTarget(*m_GBufferLump, kNothing);
    Commands.ClearDepth(*m_GBufferLump, kFarDepth);
    Commands.EndEvent();

    // Retail draws the parts sorted from near to far here (0x1408A3490, read), which changes the speed and not the picture.
    Commands.BeginEvent(L"Pre-Z");
    Commands.BeginRenderPass(*m_PreZLump);
    Commands.SetViewports({ &Viewport, 1 });
    Commands.SetScissorRects({ &Scissor, 1 });
    DrawMeshes(Commands, Meshes, MaterialPass::PreZ, FrameSlot);
    Commands.EndRenderPass();
    Commands.EndEvent();

    Commands.BeginEvent(L"G-Buffer");
    Commands.BeginRenderPass(*m_GBufferLump);
    DrawMeshes(Commands, Meshes, MaterialPass::GBuffer, FrameSlot);
    Commands.EndRenderPass();
    Commands.EndEvent();

    // The targets have to be free before a shader reads them.
    Commands.BeginRenderPass(*m_NoTargets);
    Commands.EndRenderPass();
    m_LinearDepth.Record(Commands, *m_pDevice, m_DepthView, Camera.m_Near, Camera.m_Far, FrameSlot);

    const PassGroupLighting::Inputs Sources = { m_SceneViews[FrameSlot], m_GBufferViews, m_LinearDepth.GetResult() };
    m_GroupLighting.Record(Commands, *m_pDevice, Sources, Lights, Ev, FrameSlot);

    m_PostProcess.Record(Commands, m_Effects, { GetLight(), m_DepthView, m_LinearDepth.GetResult() }, FrameSlot);

    return true;
}

void System::RecordOutput(rhi::CommandList& Commands, const rhi::DrawLump& Window, uint32_t WindowWidth, uint32_t WindowHeight)
{
    m_Oetf.Record(Commands, *m_pDevice, m_Effects.GetFullScreen(), m_Effects.GetSettings(), m_PostProcess.GetResult(), Window, WindowWidth,
                  WindowHeight, m_FrameSlot);
}

} // namespace tp::rs
