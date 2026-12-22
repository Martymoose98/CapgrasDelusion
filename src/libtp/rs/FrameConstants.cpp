#include "libtp/rs/FrameConstants.h"

#include <cstring>

namespace tp::rs
{

bool FrameConstants::ConstantSet::Initialize(rhi::Device& Device, uint32_t Size)
{
    m_Buffer = Device.CreateBuffer({ rhi::BufferFlag_Constant, Size, kFramesInFlight });

    if (!m_Buffer)
    {
        return false;
    }

    for (uint32_t Slot = 0; Slot < kFramesInFlight; ++Slot)
    {
        m_Views[Slot] = Device.CreateConstantBufferView(*m_Buffer, Slot);
    }

    return true;
}

void FrameConstants::ConstantSet::Write(uint32_t FrameSlot, const void* pData, size_t Size) const
{
    memcpy(m_Buffer->GetMemory(FrameSlot), pData, Size);
}

bool FrameConstants::Initialize(rhi::Device& Device)
{
    return m_Light.Initialize(Device, sizeof(SystemCbLight)) && m_SecondLight.Initialize(Device, sizeof(SystemCbLight)) &&
           m_LocalIbl.Initialize(Device, sizeof(SystemCbLocalIbl)) && m_RimLight.Initialize(Device, sizeof(SystemCbRimLight)) &&
           m_Resolution.Initialize(Device, sizeof(CbDynamicResolution));
}

void FrameConstants::Update(const SceneEnvironment& Environment, float Ev, float DeltaSeconds, uint32_t Width, uint32_t Height,
                            uint32_t FrameSlot)
{
    static constexpr float kWholeResolution = 1.0f; // retail's scale while the option for it is off

    const auto Find = [](const auto& Light) { return Light ? &*Light : nullptr; };

    const gx::SceneDirectionalLight* Sun = Find(Environment.m_Sun);
    const gx::SceneSkyLight* Sky = Find(Environment.m_Sky);
    const gx::SceneSkyLight* SecondSky = Find(Environment.m_SecondSky);
    const float SkyFactor = Environment.m_MeasuredEv ? m_SkyAdaptation.Update(Sky, *Environment.m_MeasuredEv, DeltaSeconds, false) : 1.0f;

    const SystemCbLight Light = MakeLightConstants(Sun, Sky, Ev, SkyFactor);
    const SystemCbLight SecondLight = MakeLightConstants(Sun, SecondSky != nullptr ? SecondSky : Sky, Ev, SkyFactor);
    const SystemCbLocalIbl LocalIbl = MakeLocalIblConstants(Find(Environment.m_LocalSky), Ev);
    const SystemCbRimLight RimLight = MakeRimLightConstants(Environment.m_CharacterLight);
    const CbDynamicResolution Resolution = CbDynamicResolution::Make(Width, Height, kWholeResolution);

    m_Light.Write(FrameSlot, &Light, sizeof(Light));
    m_SecondLight.Write(FrameSlot, &SecondLight, sizeof(SecondLight));
    m_LocalIbl.Write(FrameSlot, &LocalIbl, sizeof(LocalIbl));
    m_RimLight.Write(FrameSlot, &RimLight, sizeof(RimLight));
    m_Resolution.Write(FrameSlot, &Resolution, sizeof(Resolution));
}

} // namespace tp::rs
