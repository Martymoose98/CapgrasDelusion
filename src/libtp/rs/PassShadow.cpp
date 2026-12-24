#include "libtp/rs/PassShadow.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "libtp/rs/LightUnits.h"
#include "libtp/rs/MaterialPassInitializers.h"

namespace tp::rs
{

bool PassShadow::Initialize(rhi::Device& Device)
{
    m_WriteConstants =
        Device.CreateBuffer({ rhi::BufferFlag_Constant, sizeof(SystemCbShadowGenerate), kFramesInFlight * kMaxCascades });
    m_ReadConstants = Device.CreateBuffer({ rhi::BufferFlag_Constant, sizeof(CbShadow), kFramesInFlight });

    return m_WriteConstants && m_ReadConstants && CreateMaps(Device);
}

bool PassShadow::CreateMaps(rhi::Device& Device)
{
    static constexpr auto kFormat = static_cast<rhi::Format>(51); // 0x1407EB1C0 (read)

    m_MapSize = s_MapSize;

    rhi::TextureDesc Desc;
    Desc.m_Flags = rhi::TextureFlag_ShaderResource | rhi::TextureFlag_DepthStencil;
    Desc.m_Width = m_MapSize;
    Desc.m_Height = m_MapSize;
    Desc.m_Format = kFormat;

    for (uint32_t Cascade = 0; Cascade < kMaxCascades; ++Cascade)
    {
        const rhi::RefPtr<rhi::Texture> Target = Device.CreateTexture(("CascadeShadowMap" + std::to_string(Cascade)).c_str(), Desc);

        if (!Target)
        {
            return false;
        }

        Map& Made = m_Maps[Cascade];
        Made.m_View = Device.CreateTextureView(*Target);
        Made.m_Lump = rhi::RefPtr<rhi::DrawLump>::Adopt(new rhi::DrawLump({}, Device.CreateDepthStencilView(*Target)));

        for (uint32_t Slot = 0; Slot < kFramesInFlight; ++Slot)
        {
            Made.m_Constants[Slot] = Device.CreateConstantBufferView(*m_WriteConstants, Slot * kMaxCascades + Cascade);
        }
    }

    return true;
}

/** @brief From the map's -1 to 1 to a texture's 0 to 1, y downwards. 0x140898E70 (read). */
static K_MATH::CMatrix MakeTextureMatrix(void) noexcept
{
    K_MATH::CMatrix Matrix;
    Matrix.m_Rows[0][0] = 0.5f;
    Matrix.m_Rows[0][K_MATH::kTranslationColumn] = 0.5f;
    Matrix.m_Rows[1][1] = -0.5f;
    Matrix.m_Rows[1][K_MATH::kTranslationColumn] = 0.5f;

    return Matrix;
}

void PassShadow::WriteConstants(const SunShadowSettings& Settings, const ShadowCamera& Camera, const SunCascades& Cascades,
                                const K_MATH::CVector& Direction, uint32_t FrameSlot)
{
    const K_MATH::CMatrix ToTexture = MakeTextureMatrix();

    CbShadow Read;
    Read.m_SplitCount = static_cast<int32_t>(Cascades.m_Count);
    Read.m_ConstantBias0 = Settings.m_ConstantBias[0];
    Read.m_ConstantBias1 = Settings.m_ConstantBias[1];
    Read.m_ConstantBias2 = Settings.m_ConstantBias[2];
    Read.m_ConstantBias3 = Settings.m_ConstantBias[3];
    Read.m_SlopeScaleBias = Settings.m_SlopeScaleBias;
    Read.m_NormalOffsetScale = Settings.m_NormalOffsetScale;
    std::copy(Cascades.m_Splits.begin(), Cascades.m_Splits.end(), Read.m_SplitPosition);
    std::transform(Settings.m_Color.begin(), Settings.m_Color.end(), Read.m_ShadowColor, ToLinear);
    Read.m_ShadowColor[3] = 1.0f;
    Read.m_ShadowLimit[0] = Settings.m_FadeStart;
    Read.m_ShadowLimit[1] = Settings.m_FadeEnd;
    Read.m_ShadowMapSize[0] = static_cast<float>(m_MapSize);
    Read.m_ShadowMapSize[1] = static_cast<float>(m_MapSize);
    std::copy(Cascades.m_BlendBands.begin(), Cascades.m_BlendBands.end(), Read.m_BlendBands);
    std::copy(Settings.m_CameraBias.begin(), Settings.m_CameraBias.end(), Read.m_CameraBias);
    std::copy_n(Camera.m_View.m_Rows[2], std::size(Read.m_CameraDirection), Read.m_CameraDirection); // the view only turns and moves

    for (uint32_t Cascade = 0; Cascade < kMaxCascades; ++Cascade)
    {
        Read.m_WorldToTexture[Cascade] = ToTexture * Cascades.m_WorldToMap[Cascade];

        SystemCbShadowGenerate Write;
        Write.m_WorldToMap = Cascades.m_WorldToMap[Cascade];
        Write.m_LightDirection[0] = Direction.m_X;
        Write.m_LightDirection[1] = Direction.m_Y;
        Write.m_LightDirection[2] = Direction.m_Z;
        Write.m_NormalOffsetScale = Settings.m_NormalOffsetScale;
        Write.m_SlopeScaleBias = Settings.m_SlopeScaleBias;
        Write.m_ConstantBias = Settings.m_ConstantBias[Cascade];
        memcpy(m_WriteConstants->GetMemory(FrameSlot * kMaxCascades + Cascade), &Write, sizeof(Write));
    }

    memcpy(m_ReadConstants->GetMemory(FrameSlot), &Read, sizeof(Read));
}

void PassShadow::Record(rhi::CommandList& Commands, rhi::Device& Device, std::span<gx::SceneMesh* const> Casters,
                        const rhi::ConstantBufferView& Scene, const SunShadowSettings& Settings, const ShadowCamera& Camera,
                        const gx::CullView& Seen, const K_MATH::CVector& Direction, uint32_t FrameSlot)
{
    static constexpr float kNothingNear = 0.0f; // 1 is next to the sun
    static constexpr const wchar_t* kMapEvents[kMaxCascades] = { L"CascadeShadowMap0", L"CascadeShadowMap1", L"CascadeShadowMap2",
                                                                 L"CascadeShadowMap3" };

    if (m_MapSize != s_MapSize)
    {
        Device.WaitIdle(); // the last frame, which is still replayed, has the old ones

        if (!CreateMaps(Device))
        {
            return;
        }
    }

    const auto Side = static_cast<float>(m_MapSize);
    const D3D11_VIEWPORT Viewport = { 0.0f, 0.0f, Side, Side, 0.0f, 1.0f };
    const D3D11_RECT Scissor = { 0, 0, static_cast<LONG>(m_MapSize), static_cast<LONG>(m_MapSize) };

    K_MATH::BoundingBox Whole;

    for (const gx::SceneMesh* Mesh : Casters)
    {
        Whole.Add(Mesh->GetWorldBox());
    }

    const SunCascades Cascades = Whole.IsEmpty() ? SunCascades() : MakeSunCascades(Settings, Camera, Direction, Whole, m_MapSize);
    m_CascadeCount = std::max(Cascades.m_Count, 1u);
    WriteConstants(Settings, Camera, Cascades, Direction, FrameSlot);
    m_ReadView = Device.CreateConstantBufferView(*m_ReadConstants, FrameSlot);

    Commands.BeginEvent(L"DirectionalShadow");

    for (uint32_t Cascade = 0; Cascade < m_CascadeCount; ++Cascade)
    {
        const Map& Target = m_Maps[Cascade];
        const gx::CullView View = gx::MakeCascadeCullView(Seen, Cascades.m_WorldToMap[Cascade], Cascade);
        gx::MeshPassContext Context;
        Context.m_Pass = static_cast<uint32_t>(MaterialPass::Shadow);
        Context.m_FrameSlot = FrameSlot;
        Context.m_pScene = &Scene;
        Context.m_pShadow = Target.m_Constants[FrameSlot].Get();
        Context.m_View = View.m_Index;

        Commands.BeginEvent(kMapEvents[Cascade]);
        Commands.ClearDepth(*Target.m_Lump, kNothingNear);
        Commands.BeginRenderPass(*Target.m_Lump);
        Commands.SetViewports({ &Viewport, 1 });
        Commands.SetScissorRects({ &Scissor, 1 });

        for (gx::SceneMesh* Mesh : Cascades.m_bIsUsed[Cascade] ? Casters : std::span<gx::SceneMesh* const>())
        {
            Mesh->Cull(Device, View, FrameSlot);

            if (Mesh->IsSeen(View.m_Index))
            {
                Mesh->Draw(Commands, Context);
            }
        }

        Commands.EndRenderPass();
        Commands.EndEvent();
    }

    Commands.EndEvent();
}

void PassShadow::RecordSpotLights(rhi::CommandList& Commands, std::span<gx::SceneMesh* const> Casters,
                                  const rhi::ConstantBufferView& Scene, std::span<const gx::SceneSpotLight* const> Lights,
                                  uint32_t FrameSlot)
{
    static constexpr float kNothingNear = 0.0f; // 1 is next to the lamp

    Commands.BeginEvent(L"SpotShadow");

    for (const gx::SceneSpotLight* Light : Lights)
    {
        const uint32_t MapSize = Light->GetDescription().m_MapSize;
        const D3D11_VIEWPORT Viewport = { 0.0f, 0.0f, static_cast<float>(MapSize), static_cast<float>(MapSize), 0.0f, 1.0f };
        const D3D11_RECT Scissor = { 0, 0, static_cast<LONG>(MapSize), static_cast<LONG>(MapSize) };

        gx::MeshPassContext Context;
        Context.m_Pass = static_cast<uint32_t>(MaterialPass::Shadow);
        Context.m_FrameSlot = FrameSlot;
        Context.m_View = gx::SceneView::kSpotLamp;
        Context.m_pScene = &Scene;
        Context.m_pShadow = Light->GetShadow().Get();

        Commands.ClearDepth(Light->GetMapTarget(), kNothingNear);
        Commands.BeginRenderPass(Light->GetMapTarget());
        Commands.SetViewports({ &Viewport, 1 });
        Commands.SetScissorRects({ &Scissor, 1 });

        for (const gx::SceneMesh* Mesh : Casters)
        {
            if (Light->CanReach(Mesh->GetWorldBox()))
            {
                Mesh->Draw(Commands, Context);
            }
        }

        Commands.EndRenderPass();
    }

    Commands.EndEvent();
}

} // namespace tp::rs
