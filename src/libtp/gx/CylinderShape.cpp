#include "libtp/gx/CylinderShape.h"

#include <cmath>
#include <numbers>
#include <vector>

#include "libtp/math/KMath.h"

namespace tp::gx
{

bool CylinderShape::Initialize(rhi::Device& Device, uint32_t SideCount)
{
    static constexpr float kFullTurn = 2.0f * std::numbers::pi_v<float>;

    // The upper ring, the lower one, and the middles of both.
    std::vector<K_MATH::CVector> Vertices;

    for (const float Height : { 1.0f, -1.0f })
    {
        for (uint32_t Side = 0; Side < SideCount; ++Side)
        {
            const float Angle = static_cast<float>(Side) * kFullTurn / static_cast<float>(SideCount);
            Vertices.push_back({ std::cos(Angle), Height, std::sin(Angle) });
        }
    }

    const uint32_t Top = static_cast<uint32_t>(Vertices.size());
    const uint32_t Bottom = Top + 1;
    Vertices.push_back({ 0.0f, 1.0f, 0.0f });
    Vertices.push_back({ 0.0f, -1.0f, 0.0f });
    std::vector<uint32_t> Indices;

    for (uint32_t Side = 0; Side < SideCount; ++Side)
    {
        const uint32_t Next = (Side + 1) % SideCount;
        const uint32_t Below = Side + SideCount;
        const uint32_t NextBelow = Next + SideCount;
        Indices.insert(Indices.end(), { Side, Below, Next, Next, Below, NextBelow, Next, Top, Side, Below, Bottom, NextBelow });
    }

    const rhi::RefPtr<rhi::Buffer> Positions = Device.CreateBuffer(
        { rhi::BufferFlag_Vertex, static_cast<uint32_t>(Vertices.size() * sizeof(K_MATH::CVector)), 1, Vertices.data() });
    const rhi::RefPtr<rhi::Buffer> Order =
        Device.CreateBuffer({ rhi::BufferFlag_Index, static_cast<uint32_t>(Indices.size() * sizeof(uint32_t)), 1, Indices.data() });

    if (!Positions || !Order)
    {
        return false;
    }

    m_Vertices = Device.CreateVertexBufferView(*Positions, 0, sizeof(K_MATH::CVector));
    m_Indices = Device.CreateIndexBufferView(*Order, 0, sizeof(uint32_t));
    m_IndexCount = static_cast<uint32_t>(Indices.size());

    return m_Vertices && m_Indices;
}

void CylinderShape::Draw(rhi::CommandList& Commands) const
{
    Commands.SetVertexBuffer(*m_Vertices);
    Commands.SetIndexBuffer(*m_Indices);
    Commands.DrawIndexed(m_IndexCount);
}

} // namespace tp::gx
