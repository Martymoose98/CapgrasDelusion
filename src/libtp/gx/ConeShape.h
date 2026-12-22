#pragma once

#include <cstdint>

#include "libtp/rhi/CommandList.h"
#include "libtp/rhi/Device.h"

namespace tp::gx
{

/**
 * @brief A cone of eight sides, for the light of a lamp: its tip at the origin, its end at y = -1, and a circle of radius 1 fits into the
 * end. Class name from RTTI (vtable 0x140CE1D48); GxCentral has one, at +632.
 */
class ConeShape
{
public:
    /** @brief 0x140878D00 (read). */
    bool Initialize(rhi::Device& Device);
    void Draw(rhi::CommandList& Commands) const;

private:
    rhi::RefPtr<rhi::VertexBufferView> m_Vertices; // "cone_pos"
    rhi::RefPtr<rhi::IndexBufferView> m_Indices;   // "cone_idx"
};

} // namespace tp::gx
