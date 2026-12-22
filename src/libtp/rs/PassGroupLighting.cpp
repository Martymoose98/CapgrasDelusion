#include "libtp/rs/PassGroupLighting.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <numbers>

#include "libtp/gx/GxCentral.h"
#include "libtp/rs/LightUnits.h"

namespace tp::rs
{

static constexpr uint32_t kConstantSize = 32;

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

    return m_LightInfo && m_Program.Initialize(Device, Shaders, "rs_tile_based_deferred_c.shbin");
}

bool PassGroupLighting::CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height)
{
    static constexpr auto kFormat = static_cast<rhi::Format>(13); // that of the G-buffer's own light, R16G16B16A16_FLOAT (inferred)

    return m_Target.Initialize(Device, "LightAccum", kFormat, Width, Height);
}

/** @brief 1 / Value, but never of next to nothing. Inlined in 0x1408B84B0 (read). */
static float InverseOrLarge(float Value) noexcept
{
    static constexpr float kLeastValue = 0.01f; // 0x140D4F030

    return 1.0f / std::max(Value, kLeastValue);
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
    static constexpr float kLeastRange = 0.1f;      // 0x140D4F044
    static constexpr float kLeastFalloff = 1.0f;

    // The shader exposes the sum of all lamps, so one that ignores the exposure gets the opposite here.
    const float Intensity = Source.m_Intensity * (Source.m_bIgnoresExposure ? GetExposure(-Ev) : 1.0f);

    // It ends where it is too dark to be seen, if that is nearer. 0x140893380 (read).
    const float Range =
        Source.m_bIsPhysical ? std::min(Source.m_Range, std::sqrt(Intensity * GetExposure(Ev) / kCutOffLuminance)) : Source.m_Range;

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
        Light.m_Color[Channel] = ToLinear(Source.m_Color[Channel]) * Intensity;
    }

    Light.m_Range = Range;

    if (Source.m_bIsPhysical)
    {
        Light.m_InverseRange = InverseOrLarge(Range);
        Light.m_InverseSquaredRange = InverseOrLarge(Range * Range);
    }
    else
    {
        Light.m_Falloff = std::max(Source.m_Falloff, kLeastFalloff);
        Light.m_InverseRange = 1.0f / std::max(Range, kLeastRange);
        Light.m_InverseSquaredRange = Light.m_InverseRange * Light.m_InverseRange;
    }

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

    memcpy(m_LightInfo->GetMemory(FrameSlot), &Count, sizeof(Count));

    const rhi::RefPtr<rhi::DescriptorSet> Set = m_Program.CreateSet();
    Set->SetConstants("SystemCbScene", Sources.m_Scene);
    Set->SetConstants("CbLightInfo", Device.CreateConstantBufferView(*m_LightInfo, FrameSlot));
    Set->SetConstants("CbDynamicResolution", Sources.m_Resolution);
    Set->SetTexture("rLightBuffer", m_LightViews[FrameSlot]);
    Set->SetTexture("texLinearDepth", Sources.m_LinearDepth);

    using PassSampler = gx::MaterialPipelineInitializerBase::PassSampler;
    Set->SetTexture("texSkinLUT", Sources.m_SkinTable, gx::GxCentral::GetInstance().GetSampler(PassSampler::LinearClamp));

    Set->SetOutput("rwFinal", m_Target.m_Output);

    for (size_t Index = 0; Index < std::size(kGBufferNames); ++Index)
    {
        Set->SetTexture(kGBufferNames[Index], Sources.m_GBuffer[Index]);
    }

    Commands.BeginEvent(L"Group Lighting");
    m_Program.Dispatch(Commands, *Set, Sources.m_Size.m_Width, Sources.m_Size.m_Height);
    Commands.EndEvent();
}

} // namespace tp::rs
