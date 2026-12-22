#pragma once

#include <cstdint>

#include "libtp/rhi/CommandList.h"
#include "libtp/rhi/Device.h"

namespace tp::gx
{

/**
 * @brief A prism along y, from -1 to 1 and with its corners 1 away from the middle. The name is ours. Retail's vertices have a normal and a
 * place in a texture, too, which its one user does not read.
 */
class CylinderShape
{
public:
    /** @brief 0x1409082B0 (read), with a radius of 1 and a height of 2. */
    bool Initialize(rhi::Device& Device, uint32_t SideCount);
    void Draw(rhi::CommandList& Commands) const;

private:
    rhi::RefPtr<rhi::VertexBufferView> m_Vertices;
    rhi::RefPtr<rhi::IndexBufferView> m_Indices;
    uint32_t m_IndexCount = 0;
};

} // namespace tp::gx
