#include "libtp/rs/PassGroupLighting.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <iterator>
#include <numbers>

#include "libtp/gx/Exposure.h"
#include "libtp/gx/GxCentral.h"

namespace tp::rs
{

static constexpr uint32_t kConstantSize = 32;
static constexpr float kColorGamma = 2.2f;

bool PassGroupLighting::Initialize(rhi::Device& Device, const res::ResourcePack& Shaders)
{
    for (uint32_t Slot = 0; Slot < kFramesInFlight; ++Slot)
    {
        m_Lights[Slot] = Device.CreateBuffer(
            { rhi::BufferFlag_ShaderResource, kMaxLights * sizeof(PointSpotLight), 1, nullptr, sizeof(PointSpotLight) });

        if (!m_Lights[Slot])
        {
            return false;
        }

        m_LightViews[Slot] = Device.CreateBufferView(*m_Lights[Slot]);
    }

    m_LightInfo = Device.CreateBuffer({ rhi::BufferFlag_Constant, kConstantSize, kFramesInFlight });
    m_Resolution = Device.CreateBuffer({ rhi::BufferFlag_Constant, kConstantSize, kFramesInFlight });

    return m_LightInfo && m_Resolution && m_Program.Initialize(Device, Shaders, "rs_tile_based_deferred_c.shbin");
}

bool PassGroupLighting::CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height)
{
    static constexpr auto kFormat = static_cast<rhi::Format>(13); // that of the G-buffer's own light, R16G16B16A16_FLOAT (inferred)

    m_Width = Width;
    m_Height = Height;

    return m_Target.Initialize(Device, "LightAccum", kFormat, Width, Height);
}

/** @brief 1 / Value, but never of nothing. Retail compares with 1.2e-7. */
static float InverseOrLarge(float Value) noexcept
{
    return 1.0f / std::max(Value, FLT_EPSILON);
}

/** @brief The smallest sphere round a cone. 0x1408940B0 (read). */
static void MakeConeSphere(const GroupLight& Source, float Range, PointSpotLight& Target) noexcept
{
    static constexpr float kFlatCone = std::numbers::pi_v<float> / 4.0f;

    const float HalfAngle = Source.m_OuterAngle / 2.0f;
    const float Cosine = std::cos(HalfAngle);
    const bool IsSteep = HalfAngle <= kFlatCone;
    const float Distance = IsSteep ? Range / (2.0f * Cosine) : Range * Cosine;
    const K_MATH::CVector Center = Source.m_Position + Source.m_Direction * Distance;

    Target.m_Center[0] = Center.m_X;
    Target.m_Center[1] = Center.m_Y;
    Target.m_Center[2] = Center.m_Z;
    Target.m_Radius = IsSteep ? Distance : std::sin(HalfAngle) * Range;
}

PointSpotLight PassGroupLighting::MakeLight(const GroupLight& Source, float Ev) noexcept
{
    static constexpr float kCutOffLuminance = 0.5f; // 0x140893510 with 0x14151DA34 (read)

    const float Exposed = Source.m_Intensity * gx::GetExposureNormalizeFactor(Ev);

    // It ends where it is too dark to be seen, if that is nearer. 0x140893380 (read).
    const float Range = std::min(Source.m_Range, std::sqrt(Exposed / kCutOffLuminance));

    PointSpotLight Light = {};
    Light.m_WorldPosition[0] = Source.m_Position.m_X;
    Light.m_WorldPosition[1] = Source.m_Position.m_Y;
    Light.m_WorldPosition[2] = Source.m_Position.m_Z;
    Light.m_bIsSpot = Source.m_bIsSpot ? 1.0f : 0.0f;
    std::copy(std::begin(Light.m_WorldPosition), std::end(Light.m_WorldPosition), Light.m_Center);
    Light.m_Radius = Range;

    // Not exposed: the shader multiplies the sum of all lamps by gExposureNormalizeFactor.
    for (size_t Channel = 0; Channel < std::size(Light.m_Color); ++Channel)
    {
        Light.m_Color[Channel] = std::pow(Source.m_Color[Channel], kColorGamma) * Source.m_Intensity;
    }

    Light.m_Range = Range;
    Light.m_InverseRange = InverseOrLarge(Range);
    Light.m_InverseSquaredRange = InverseOrLarge(Range * Range);
    Light.m_Unknown3C = 1.0f;
    Light.m_bEnableSpecular = 1;

    if (Source.m_bIsSpot)
    {
        const float CosineOuter = std::cos(Source.m_OuterAngle / 2.0f);
        const float CosineInner = std::cos(Source.m_InnerAngle / 2.0f);

        MakeConeSphere(Source, Range, Light);
        Light.m_SpotDirection[0] = Source.m_Direction.m_X;
        Light.m_SpotDirection[1] = Source.m_Direction.m_Y;
        Light.m_SpotDirection[2] = Source.m_Direction.m_Z;
        Light.m_CosineOuter = CosineOuter;
        Light.m_InverseCosineRange = InverseOrLarge(CosineInner - CosineOuter);
    }

    return Light;
}

void PassGroupLighting::Record(rhi::CommandList& Commands, rhi::Device& Device, const Inputs& Sources, std::span<const GroupLight> Lights,
                               float Ev, uint32_t FrameSlot)
{
    static constexpr const char* kGBufferNames[] = { "texGBuffer0", "texGBuffer1", "texLightAccumRead", "texGBuffer3", "texGBuffer4" };

    const uint32_t Count = static_cast<uint32_t>(std::min<size_t>(Lights.size(), kMaxLights));
    auto* Target = reinterpret_cast<PointSpotLight*>(m_Lights[FrameSlot]->GetMemory(0));
    std::transform(Lights.begin(), Lights.begin() + Count, Target, [Ev](const GroupLight& Light) { return MakeLight(Light, Ev); });

    const float Width = static_cast<float>(m_Width);
    const float Height = static_cast<float>(m_Height);
    const float Resolution[] = { Width, Height, Width, Height, 1.0f, 1.0f, 1.0f, 1.0f };
    memcpy(m_LightInfo->GetMemory(FrameSlot), &Count, sizeof(Count));
    memcpy(m_Resolution->GetMemory(FrameSlot), Resolution, sizeof(Resolution));

    const rhi::RefPtr<rhi::DescriptorSet> Set = m_Program.CreateSet();
    Set->SetConstants("SystemCbScene", Sources.m_Scene);
    Set->SetConstants("CbLightInfo", Device.CreateConstantBufferView(*m_LightInfo, FrameSlot));
    Set->SetConstants("CbDynamicResolution", Device.CreateConstantBufferView(*m_Resolution, FrameSlot));
    Set->SetTexture("rLightBuffer", m_LightViews[FrameSlot]);
    Set->SetTexture("texLinearDepth", Sources.m_LinearDepth);

    // Only for skin: the resident texture "preintegrated_skin_lut" is not brought yet.
    using PassSampler = gx::MaterialPipelineInitializerBase::PassSampler;
    Set->SetTexture("texSkinLUT", {});
    Set->SetSampler("texSkinLUT_s", gx::GxCentral::GetInstance().GetSampler(PassSampler::LinearWrap));

    Set->SetOutput("rwFinal", m_Target.m_Output);

    for (size_t Index = 0; Index < std::size(kGBufferNames); ++Index)
    {
        Set->SetTexture(kGBufferNames[Index], Sources.m_GBuffer[Index]);
    }

    Commands.BeginEvent(L"Group Lighting");
    m_Program.Dispatch(Commands, *Set, m_Width, m_Height);
    Commands.EndEvent();
}

} // namespace tp::rs
