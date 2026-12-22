#pragma once

#include <array>
#include <cstdint>

#include "libtp/rhi/Device.h"
#include "libtp/rs/SceneLights.h"
#include "libtp/rs/SystemBuffers.h"

namespace tp::rs
{

/**
 * @brief The buffers of System that follow from a frame's light and size, two of each, one for every frame that may be under way. Retail
 * keeps them in System itself, at +0x20 to +0x190, and hands their views and the sky's textures to its passes with its slot 18,
 * 0x1407E5B80.
 */
class FrameConstants
{
public:
    static constexpr uint32_t kFramesInFlight = 2;

    using View = rhi::RefPtr<rhi::ConstantBufferView>;

    bool Initialize(rhi::Device& Device);

    void Update(const SceneLights& Lights, float DeltaSeconds, const CbDynamicResolution& Resolution, uint32_t FrameSlot);

    const View& GetLight(uint32_t FrameSlot) const noexcept { return m_Light.m_Views[FrameSlot]; }             // SystemCbLight
    const View& GetSecondLight(uint32_t FrameSlot) const noexcept { return m_SecondLight.m_Views[FrameSlot]; } // with the second sky
    const View& GetLocalIbl(uint32_t FrameSlot) const noexcept { return m_LocalIbl.m_Views[FrameSlot]; }       // SystemCbLocalIbl
    const View& GetRimLight(uint32_t FrameSlot) const noexcept { return m_RimLight.m_Views[FrameSlot]; }       // SystemCbRimLight
    const View& GetResolution(uint32_t FrameSlot) const noexcept { return m_Resolution.m_Views[FrameSlot]; }   // CbDynamicResolution

private:
    struct ConstantSet
    {
        rhi::RefPtr<rhi::Buffer> m_Buffer;
        std::array<View, kFramesInFlight> m_Views;

        bool Initialize(rhi::Device& Device, uint32_t Size);
        void Write(uint32_t FrameSlot, const void* pData, size_t Size) const;
    };

    ConstantSet m_Light;
    ConstantSet m_SecondLight;
    ConstantSet m_LocalIbl;
    ConstantSet m_RimLight;
    ConstantSet m_Resolution;
    SkyAdaptation m_SkyAdaptation;
};

} // namespace tp::rs
