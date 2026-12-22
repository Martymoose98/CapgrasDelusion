#pragma once

#include <array>
#include <cstdint>
#include <cstring>

#include "libtp/rhi/Device.h"

namespace tp::gx
{

/** @brief The constants of one draw, with a version for every frame that may be under way. Retail's object for it is 32 bytes (0x140878AF0). */
template <typename T>
class PassConstants
{
public:
    static constexpr uint32_t kFramesInFlight = 2;

    bool Initialize(rhi::Device& Device)
    {
        m_Buffer = Device.CreateBuffer({ rhi::BufferFlag_Constant, sizeof(T), kFramesInFlight });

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

    /** @brief Once a frame. */
    const rhi::RefPtr<rhi::ConstantBufferView>& Write(uint32_t FrameSlot, const T& Value) const
    {
        memcpy(m_Buffer->GetMemory(FrameSlot), &Value, sizeof(T));

        return m_Views[FrameSlot];
    }

private:
    rhi::RefPtr<rhi::Buffer> m_Buffer;
    std::array<rhi::RefPtr<rhi::ConstantBufferView>, kFramesInFlight> m_Views;
};

} // namespace tp::gx
