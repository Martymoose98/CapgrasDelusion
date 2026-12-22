#pragma once

#include "libtp/rhi/CommandList.h"
#include "libtp/rhi/Device.h"

namespace tp::gx
{

/** @brief Twenty triangles round a ball with a radius of 1, which touches each of them from the inside. Class name from RTTI. */
class IcosahedronShape
{
public:
    /** @brief 0x140879020 (read). */
    bool Initialize(rhi::Device& Device);
    void Draw(rhi::CommandList& Commands) const;

private:
    rhi::RefPtr<rhi::VertexBufferView> m_Vertices; // "icosahedron_pos"
    rhi::RefPtr<rhi::IndexBufferView> m_Indices;   // "icosahedron_idx"
};

} // namespace tp::gx
