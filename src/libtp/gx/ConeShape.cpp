#include "libtp/gx/ConeShape.h"

#include <array>
#include <cmath>
#include <iterator>
#include <numbers>

#include "libtp/math/KMath.h"

namespace tp::gx
{

static constexpr uint32_t kSideCount = 8;
static constexpr uint32_t kVertexCount = kSideCount + 1; // the tip is the first

/** @brief The sides, then the end; the numbers of 0x140878D00. */
static constexpr uint16_t kIndices[] = {
    0, 1, 2, 0, 2, 3, 0, 3, 4, 0, 4, 5, 0, 5, 6, 0, 6, 7, 0, 7, 8, 0, 8, 1, // sides
    8, 2, 1, 2, 4, 3, 4, 6, 5, 6, 8, 7, 2, 6, 4, 2, 8, 6,                   // end
};

bool ConeShape::Initialize(rhi::Device& Device)
{
    static constexpr float kAnglePerSide = 2.0f * std::numbers::pi_v<float> / kSideCount;

    const float Radius = 1.0f / std::cos(kAnglePerSide / 2.0f);
    std::array<K_MATH::CVector, kVertexCount> Vertices = {};

    for (uint32_t Side = 0; Side < kSideCount; ++Side)
    {
        const float Angle = static_cast<float>(Side) * kAnglePerSide;
        Vertices[Side + 1] = { std::cos(Angle) * Radius, -1.0f, std::sin(Angle) * Radius };
    }

    const rhi::RefPtr<rhi::Buffer> Positions = Device.CreateBuffer({ rhi::BufferFlag_Vertex, sizeof(Vertices), 1, Vertices.data() });
    const rhi::RefPtr<rhi::Buffer> Indices = Device.CreateBuffer({ rhi::BufferFlag_Index, sizeof(kIndices), 1, kIndices });

    if (!Positions || !Indices)
    {
        return false;
    }

    m_Vertices = Device.CreateVertexBufferView(*Positions, 0, sizeof(K_MATH::CVector));
    m_Indices = Device.CreateIndexBufferView(*Indices, 0, sizeof(uint16_t));

    return m_Vertices && m_Indices;
}

void ConeShape::Draw(rhi::CommandList& Commands) const
{
    Commands.SetVertexBuffer(*m_Vertices);
    Commands.SetIndexBuffer(*m_Indices);
    Commands.DrawIndexed(static_cast<uint32_t>(std::size(kIndices)));
}

} // namespace tp::gx
