#include "libtp/rs/PassBombCylinder.h"

#include <algorithm>

#include "libtp/gx/GxCentral.h"
#include "libtp/gx/PictureTarget.h"
#include "libtp/rs/LightUnits.h"

namespace tp::rs
{

bool PassBombCylinder::Initialize(rhi::Device& Device, const res::ResourcePack& Shaders)
{
    static constexpr uint32_t kSideCount = 10;
    static constexpr D3D11_INPUT_ELEMENT_DESC kElements[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };

    // The far side of the shape, wherever the scene lies in front of it: so it works from inside of it as well.
    rhi::PipelineDesc State;
    State.m_VertexShader = FindShader(Shaders, "rs_bomb_cylinder_vv.shbin");
    State.m_InputElements = kElements;
    State.m_Blend = rhi::BlendMode::Alpha;
    State.m_CullMode = D3D11_CULL_FRONT;
    State.m_bDepthTest = true;
    State.m_DepthFunction = D3D11_COMPARISON_GREATER_EQUAL;

    rhi::PipelineDesc SphereState = State;
    SphereState.m_VertexShader = FindShader(Shaders, "rs_bomb_sphere_vv.shbin");

    return State.m_VertexShader && SphereState.m_VertexShader && m_Cylinder.Initialize(Device, kSideCount) && m_Sphere.Initialize(Device) &&
           m_CylinderProgram.Initialize(Device, Shaders, "rs_bomb_cylinder_p.shbin", State) &&
           m_SphereProgram.Initialize(Device, Shaders, "rs_bomb_sphere_p.shbin", SphereState);
}

static CbBombMaterial MakeMaterial(const BombMaterial& Source) noexcept
{
    static constexpr size_t kColorCount = 3; // the fourth number of each is no colour

    CbBombMaterial Result = { Source, {} };

    for (float* Color : { Result.m_Material.m_LineColor, Result.m_Material.m_InnerColor, Result.m_Material.m_GradientColor })
    {
        std::transform(Color, Color + kColorCount, Color, [](float Channel) { return ToLinear(Channel); }); // 0x14086ED90 (read in parts)
    }

    return Result;
}

template <typename Shape>
void PassBombCylinder::Draw(rhi::CommandList& Commands, const Inputs& Sources, const ScreenProgram& Program, const Shape& Mesh,
                            std::span<const SceneBomb> Bombs, size_t FirstConstants, uint32_t FrameSlot) const
{
    using PassSampler = gx::MaterialPipelineInitializerBase::PassSampler;

    for (size_t Index = 0; Index < Bombs.size(); ++Index)
    {
        const SceneBomb& Bomb = Bombs[Index];
        const Constants& Numbers = *m_Constants[FirstConstants + Index];
        const CbBombTransform Transform = { { Bomb.m_Center.m_X, Bomb.m_Center.m_Y, Bomb.m_Center.m_Z }, Bomb.m_Radius, Bomb.m_Height, {} };

        const rhi::RefPtr<rhi::DescriptorSet> Set = Program.CreateSet();
        Set->SetConstants("SystemCbScene", Sources.m_Scene);
        Set->SetConstants("CbDynamicResolution", Sources.m_Resolution);
        Set->SetConstants("CbTransform", Numbers.m_Transform.Write(FrameSlot, Transform));
        Set->SetConstants("CbMaterial", Numbers.m_Material.Write(FrameSlot, MakeMaterial(Bomb.m_Material)));
        Set->SetTexture("texLinearDepth", Sources.m_LinearDepth, gx::GxCentral::GetInstance().GetSampler(PassSampler::LinearWrap));

        Commands.SetPipelineState(*Program.m_State);
        Commands.SetDescriptorSet(*Set);
        Mesh.Draw(Commands);
        Commands.ResetDescriptorSet(*Set);
    }
}

void PassBombCylinder::Record(rhi::CommandList& Commands, rhi::Device& Device, const Inputs& Sources, const rhi::DrawLump& Light,
                              uint32_t FrameSlot)
{
    const size_t Count = Sources.m_Cylinders.size() + Sources.m_Spheres.size();

    if (Count == 0)
    {
        return;
    }

    while (m_Constants.size() < Count)
    {
        auto New = std::make_unique<Constants>();

        if (!New->m_Transform.Initialize(Device) || !New->m_Material.Initialize(Device))
        {
            return;
        }

        m_Constants.push_back(std::move(New));
    }

    Commands.BeginEvent(L"BombCylinder");
    Commands.BeginRenderPass(Light);
    gx::SetViewport(Commands, 0.0f, 0.0f, static_cast<float>(Sources.m_Size.m_Width), static_cast<float>(Sources.m_Size.m_Height));
    Draw(Commands, Sources, m_CylinderProgram, m_Cylinder, Sources.m_Cylinders, 0, FrameSlot);
    Commands.EndEvent();

    Commands.BeginEvent(L"BombSphere");
    Draw(Commands, Sources, m_SphereProgram, m_Sphere, Sources.m_Spheres, Sources.m_Cylinders.size(), FrameSlot);
    Commands.EndRenderPass();
    Commands.EndEvent();
}

} // namespace tp::rs
