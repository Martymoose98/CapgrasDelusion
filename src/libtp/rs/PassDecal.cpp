#include "libtp/rs/PassDecal.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>

#include "capgras/Log.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/PictureTarget.h"
#include "libtp/rs/LightUnits.h"

namespace tp::rs
{

using PassSampler = gx::MaterialPipelineInitializerBase::PassSampler;

/** @brief The faces of the box, two triangles each; the numbers of 0x1408ABFB0. */
static constexpr uint16_t kIndices[] = { 0, 2, 1, 1, 2, 3, 2, 6, 3, 3, 6, 7, 4, 5, 6, 5, 7, 6,
                                         0, 1, 4, 1, 5, 4, 1, 3, 7, 1, 7, 5, 0, 4, 2, 2, 4, 6 };

/** @brief A blending by the opacity, and what becomes of the target's own fourth number. */
static constexpr D3D11_RENDER_TARGET_BLEND_DESC MakeBlend(D3D11_BLEND SourceAlpha, D3D11_BLEND TargetAlpha) noexcept
{
    return { TRUE,        D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD,
             SourceAlpha, TargetAlpha,           D3D11_BLEND_OP_ADD,        D3D11_COLOR_WRITE_ENABLE_ALL };
}

static constexpr D3D11_RENDER_TARGET_BLEND_DESC kKeepsAlpha = MakeBlend(D3D11_BLEND_ZERO, D3D11_BLEND_ONE); // 0x14152BC58
static constexpr D3D11_RENDER_TARGET_BLEND_DESC kTakesAlpha = MakeBlend(D3D11_BLEND_ONE, D3D11_BLEND_ZERO); // 0x14152BC80
static constexpr D3D11_RENDER_TARGET_BLEND_DESC kBlendsAlpha =
    MakeBlend(D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA); // 0x14152BB40

bool PassDecal::CreateBox(rhi::Device& Device)
{
    static constexpr K_MATH::CVector kCorners[] = { { -1.0f, 1.0f, -1.0f }, { 1.0f, 1.0f, -1.0f },   { -1.0f, 1.0f, 1.0f },
                                                    { 1.0f, 1.0f, 1.0f },   { -1.0f, -1.0f, -1.0f }, { 1.0f, -1.0f, -1.0f },
                                                    { -1.0f, -1.0f, 1.0f }, { 1.0f, -1.0f, 1.0f } };

    const rhi::RefPtr<rhi::Buffer> Positions = Device.CreateBuffer({ rhi::BufferFlag_Vertex, sizeof(kCorners), 1, kCorners });
    const rhi::RefPtr<rhi::Buffer> Indices = Device.CreateBuffer({ rhi::BufferFlag_Index, sizeof(kIndices), 1, kIndices });

    if (!Positions || !Indices)
    {
        return false;
    }

    m_Vertices = Device.CreateVertexBufferView(*Positions, 0, sizeof(K_MATH::CVector));
    m_Indices = Device.CreateIndexBufferView(*Indices, 0, sizeof(uint16_t));

    return m_Vertices && m_Indices;
}

bool PassDecal::Initialize(rhi::Device& Device, const res::ResourcePack& Shaders)
{
    static constexpr D3D11_INPUT_ELEMENT_DESC kElements[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };

    rhi::PipelineDesc State;
    State.m_VertexShader = FindShader(Shaders, "rs_decal_vv.shbin");
    State.m_InputElements = kElements;
    State.m_BlendTargetCount = kTargetCount;
    State.m_BlendTargets[0] = kKeepsAlpha;
    State.m_BlendTargets[1] = kKeepsAlpha;
    State.m_BlendTargets[2] = kTakesAlpha;
    State.m_BlendTargets[3] = kTakesAlpha;
    State.m_CullMode = D3D11_CULL_FRONT; // the box's faces go the other way round
    State.m_bDepthTest = true;

    rhi::PipelineDesc ShiningState = State;
    ShiningState.m_BlendTargets[3] = kBlendsAlpha;

    return State.m_VertexShader && CreateBox(Device) && m_Program.Initialize(Device, Shaders, "rs_gi_decal_3_p.shbin", State) &&
           m_ShiningProgram.Initialize(Device, Shaders, "rs_gi_decal_4_p.shbin", ShiningState);
}

static void Store(const K_MATH::CMatrix& Matrix, float (&Rows)[3][4]) noexcept
{
    for (size_t Row = 0; Row < std::size(Rows); ++Row)
    {
        std::copy(std::begin(Matrix.m_Rows[Row]), std::end(Matrix.m_Rows[Row]), Rows[Row]);
    }
}

CbDecalMatrix PassDecal::MakeMatrix(const gx::SceneDecal& Decal) noexcept
{
    const K_MATH::CMatrix World = K_MATH::ScaleAxes(Decal.m_Place, Decal.m_Size);
    K_MATH::CMatrix Turn = Decal.m_Place;
    Turn.SetColumn(K_MATH::kTranslationColumn, {});

    CbDecalMatrix Result;
    Store(World, Result.m_World);
    Store(K_MATH::Inverse(World), Result.m_InvWorld);
    Store(Turn, Result.m_WorldRotOnly);

    return Result;
}

CbDecalColor PassDecal::MakeColor(const gx::SceneDecal& Decal) noexcept
{
    CbDecalColor Result = {};

    for (size_t Channel = 0; Channel < std::size(Decal.m_Color); ++Channel)
    {
        Result.m_BaseColor[Channel] = ToLinear(Decal.m_Color[Channel]);
        Result.m_EmissiveIntensity[Channel] = ToLinear(Decal.m_Light[Channel]) * Decal.m_LightFactor;
    }

    Result.m_BaseColor[3] = Decal.m_Opacity;

    return Result;
}

CbDecal PassDecal::MakeShape(const gx::SceneDecal& Decal) noexcept
{
    static constexpr float kQuarterTurn = std::numbers::pi_v<float> / 2.0f;
    const auto Invert = [](float Range) { return Range > 0.0f ? 1.0f / Range : 0.0f; };

    CbDecal Result = {};
    Result.m_bEnabledAlphaFadeByAngle = Decal.m_bFadesByAngle ? 1 : 0;
    Result.m_bEnabledAlphaFadeByBoxHeight = Decal.m_bFadesByHeight ? 1 : 0;
    Result.m_bEnabledAlphaTest = Decal.m_bDissolves ? 1 : 0;

    const float Angle = Decal.m_AngleStart * kQuarterTurn;
    Result.m_AngleFadeOutStartCosTheta = std::cos(Angle);
    Result.m_AngleFadeOutEndCosTheta = std::cos(Angle + (kQuarterTurn - Angle) * Decal.m_AngleEnd);
    Result.m_AngleFadeOutReciprocalCosDifference = Invert(Result.m_AngleFadeOutStartCosTheta - Result.m_AngleFadeOutEndCosTheta);

    const float Half = K_MATH::GetLength(Decal.m_Place.GetColumn(K_MATH::kUpColumn)) * Decal.m_Size.m_Y * 0.5f;
    const float Start = Half * Decal.m_HeightStart;
    Result.m_BoxHeight = Half;
    Result.m_HeightFadeOutStartBoxHeight = Start;
    Result.m_HeightFadeOutEndBoxHeight = Start + (Half - Start) * Decal.m_HeightEnd;
    Result.m_HeightFadeOutReciprocalRange = Invert(Result.m_HeightFadeOutEndBoxHeight - Start);

    Result.m_AlphaTestThreshold = Decal.m_Dissolved;
    Result.m_Thickness = Decal.m_Thickness;
    Result.m_CylinderProjectionAngleRate = Decal.m_CylinderRate;

    return Result;
}

void PassDecal::Record(rhi::CommandList& Commands, rhi::Device& Device, const Inputs& Sources, uint32_t FrameSlot)
{
    static constexpr const char* kProbeNames[] = { "texProbeCoeffR", "texProbeCoeffG", "texProbeCoeffB" };

    if (Sources.m_Decals.empty())
    {
        return;
    }

    while (m_Constants.size() < Sources.m_Decals.size())
    {
        auto New = std::make_unique<Constants>();

        if (!New->m_Matrix.Initialize(Device) || !New->m_Color.Initialize(Device) || !New->m_Shape.Initialize(Device))
        {
            return;
        }

        m_Constants.push_back(std::move(New));
    }

    const gx::GxCentral& Central = gx::GxCentral::GetInstance();
    PassSampler Sampler = PassSampler::LinearWrap;

    Commands.BeginEvent(L"Decal");
    Commands.BeginRenderPass(*Sources.m_pTarget);
    gx::SetViewport(Commands, 0.0f, 0.0f, static_cast<float>(Sources.m_Size.m_Width), static_cast<float>(Sources.m_Size.m_Height));
    Commands.SetVertexBuffer(*m_Vertices);
    Commands.SetIndexBuffer(*m_Indices);

    for (size_t Index = 0; Index < Sources.m_Decals.size(); ++Index)
    {
        const gx::SceneDecal& Decal = Sources.m_Decals[Index];
        const Constants& Numbers = *m_Constants[Index];

        if (!Decal.m_BaseColor || !Decal.m_Normal || !Decal.m_Orm)
        {
            capgras::NotBuilt(0x1408ACCB0, "decals without a colour, normals, or roughness and metal");
            continue;
        }

        const ScreenProgram& Program = Decal.m_Emissive ? m_ShiningProgram : m_Program;
        const rhi::RefPtr<rhi::DescriptorSet> Set = Program.CreateSet();
        Set->SetConstants("SystemCbScene", Sources.m_Scene);
        Set->SetConstants("CbDynamicResolution", Sources.m_Resolution);
        Set->SetConstants("CbDecalMatrix", Numbers.m_Matrix.Write(FrameSlot, MakeMatrix(Decal)));
        Set->SetConstants("CbDecalColor", Numbers.m_Color.Write(FrameSlot, MakeColor(Decal)));
        Set->SetConstants("CbDecal", Numbers.m_Shape.Write(FrameSlot, MakeShape(Decal)));
        Set->SetTexture("texLinearDepth", Sources.m_LinearDepth, Central.GetSampler(Sampler));

        if (Decal.m_Emissive)
        {
            Set->SetTexture("texEmissive", Decal.m_Emissive, Central.GetSampler(Sampler));
        }

        Set->SetTexture("texBaseColor", Decal.m_BaseColor, Central.GetSampler(Sampler));
        Set->SetTexture("texNormal", Decal.m_Normal, Central.GetSampler(Sampler));
        Set->SetTexture("texORM", Decal.m_Orm, Central.GetSampler(Sampler));

        const gx::IndirectLight& Light = *Sources.m_pIndirectLight;
        Set->SetConstants("SystemCbLightProbe", Sources.m_LightProbe);
        Set->SetTexture("texProbeIndirection", Light.m_ProbeIndirection, Central.GetSampler(PassSampler::PointClamp));

        for (size_t Color = 0; Color < std::size(kProbeNames); ++Color)
        {
            Set->SetTexture(kProbeNames[Color], Light.m_ProbeCoefficients[Color], Central.GetSampler(PassSampler::LinearClamp));
        }

        // Retail uses this sampler for the pictures of all decals behind the first, too; kept.
        Sampler = PassSampler::LinearClamp;
        Set->SetTexture("texIrradiance", Light.m_Black, Central.GetSampler(Sampler));
        Set->SetTexture("texDirection", Light.m_Black, Central.GetSampler(Sampler));

        Commands.SetPipelineState(*Program.m_State);
        Commands.SetDescriptorSet(*Set);
        Commands.DrawIndexed(static_cast<uint32_t>(std::size(kIndices)));
        Commands.ResetDescriptorSet(*Set);
    }

    Commands.EndRenderPass();
    Commands.EndEvent();
}

} // namespace tp::rs
