#include "libtp/gx/IcosahedronShape.h"

#include <cmath>
#include <iterator>
#include <numbers>

#include "libtp/math/KMath.h"

namespace tp::gx
{

/** @brief The faces, those with a side along an axis first; the numbers of 0x140879020. */
static constexpr uint16_t kIndices[] = {
    0,  8, 1,  1,  10, 0,  3, 9, 2, 2, 11, 3, 4, 0, 5, 5, 2, 4,  7, 1, 6, 6, 3, 7,  8, 4, 9, 9, 6,  8,
    11, 5, 10, 10, 7,  11, 0, 4, 8, 0, 10, 5, 1, 8, 6, 1, 7, 10, 2, 9, 4, 2, 5, 11, 3, 6, 9, 3, 11, 7,
};

bool IcosahedronShape::Initialize(rhi::Device& Device)
{
    // Half an edge of the solid whose faces are 1 away from the middle, and that times the golden ratio.
    const float Short = 6.0f / (3.0f * std::numbers::sqrt3_v<float> + std::sqrt(15.0f));
    const float Long = Short * std::numbers::phi_v<float>;
    const K_MATH::CVector Vertices[] = {
        { Short, Long, 0.0f }, { -Short, Long, 0.0f }, { Short, -Long, 0.0f }, { -Short, -Long, 0.0f },
        { Long, 0.0f, Short }, { Long, 0.0f, -Short }, { -Long, 0.0f, Short }, { -Long, 0.0f, -Short },
        { 0.0f, Short, Long }, { 0.0f, -Short, Long }, { 0.0f, Short, -Long }, { 0.0f, -Short, -Long },
    };

    const rhi::RefPtr<rhi::Buffer> Positions = Device.CreateBuffer({ rhi::BufferFlag_Vertex, sizeof(Vertices), 1, Vertices });
    const rhi::RefPtr<rhi::Buffer> Indices = Device.CreateBuffer({ rhi::BufferFlag_Index, sizeof(kIndices), 1, kIndices });

    if (!Positions || !Indices)
    {
        return false;
    }

    m_Vertices = Device.CreateVertexBufferView(*Positions, 0, sizeof(K_MATH::CVector));
    m_Indices = Device.CreateIndexBufferView(*Indices, 0, sizeof(uint16_t));

    return m_Vertices && m_Indices;
}

void IcosahedronShape::Draw(rhi::CommandList& Commands) const
{
    Commands.SetVertexBuffer(*m_Vertices);
    Commands.SetIndexBuffer(*m_Indices);
    Commands.DrawIndexed(static_cast<uint32_t>(std::size(kIndices)));
}

} // namespace tp::gx
