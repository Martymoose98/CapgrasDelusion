#include "cgl/collision/CgoData.h"

#include <cstring>

#include "capgras/ByteRange.h"

namespace cgl::collision
{

CVector MeshView::GetPosition(uint32_t Index) const noexcept
{
    CVector Position;
    memcpy(&Position, m_VertexBytes.data() + size_t{ Index } * GetVertexSize(m_Vertices), sizeof(Position));

    return Position;
}

uint32_t GetVertexSize(CgoMesh::Vertices Vertices) noexcept
{
    switch (Vertices)
    {
    case CgoMesh::Vertices_BoneEach:
        return sizeof(CgoVertexBone);
    case CgoMesh::Vertices_FourBones:
        return sizeof(CgoVertexWeights);
    default:
        return sizeof(CVector);
    }
}

static CgoMesh::Vertices GetVertices(const CgoMesh& Mesh) noexcept
{
    return static_cast<CgoMesh::Vertices>(Mesh.m_Flags & CgoMesh::kVerticesMask);
}

CgoData::CgoData(std::span<const uint8_t> File) noexcept : m_File(File)
{
    if (File.size() < sizeof(CgoHeader) || memcmp(File.data(), CgoHeader::kMagic, sizeof(CgoHeader::kMagic)) != 0)
    {
        return;
    }

    m_pHeader = reinterpret_cast<const CgoHeader*>(File.data());

    if (!IsWhole())
    {
        m_pHeader = nullptr;
    }
}

bool CgoData::IsWhole(void) const noexcept
{
    const capgras::ByteRange Bytes(m_File.data(), m_File.size());
    const uint8_t* pStart = m_File.data();

    if (!Bytes.ContainsArray(reinterpret_cast<const uint32_t*>(pStart + m_pHeader->m_MeshesOffset), m_pHeader->m_MeshCount) ||
        !Bytes.Contains(pStart + m_pHeader->m_NamesOffset, uint64_t{ m_pHeader->m_NameCount } * CgoHeader::kNameSize))
    {
        return false;
    }

    for (uint32_t Index = 0; Index < m_pHeader->m_MeshCount; ++Index)
    {
        const CgoMesh* pMesh = GetRecord(Index);

        if (!Bytes.Contains(pMesh, sizeof(CgoMesh)) ||
            !Bytes.Contains(pStart + pMesh->m_VerticesOffset, uint64_t{ pMesh->m_VertexCount } * GetVertexSize(GetVertices(*pMesh))) ||
            !Bytes.ContainsArray(reinterpret_cast<const CgoTriangle*>(pStart + pMesh->m_TrianglesOffset), pMesh->m_TriangleCount))
        {
            return false;
        }

        const std::span Triangles(reinterpret_cast<const CgoTriangle*>(pStart + pMesh->m_TrianglesOffset), pMesh->m_TriangleCount);

        for (const CgoTriangle& Triangle : Triangles)
        {
            for (const uint16_t Corner : Triangle.m_Corners)
            {
                if (Corner >= pMesh->m_VertexCount)
                {
                    return false;
                }
            }
        }
    }

    return true;
}

size_t CgoData::GetUsedSize(void) const noexcept
{
    if (m_pHeader == nullptr)
    {
        return 0;
    }

    size_t Size = sizeof(CgoHeader) + size_t{ m_pHeader->m_NameCount } * CgoHeader::kNameSize;

    for (uint32_t Index = 0; Index < m_pHeader->m_MeshCount; ++Index)
    {
        const MeshView Mesh = GetMesh(Index);
        Size += sizeof(uint32_t) + sizeof(CgoMesh) + Mesh.m_VertexBytes.size() + Mesh.m_Triangles.size_bytes();
    }

    return Size;
}

const CgoMesh* CgoData::GetRecord(uint32_t Index) const noexcept
{
    const uint8_t* pStart = m_File.data();
    const auto* pTable = reinterpret_cast<const uint32_t*>(pStart + m_pHeader->m_MeshesOffset);

    return reinterpret_cast<const CgoMesh*>(pStart + pTable[Index]);
}

MeshView CgoData::GetMesh(uint32_t Index) const noexcept
{
    if (Index >= GetMeshCount())
    {
        return {};
    }

    const uint8_t* pStart = m_File.data();
    const CgoMesh& Mesh = *GetRecord(Index);
    MeshView View;

    if (Mesh.m_Name < m_pHeader->m_NameCount)
    {
        View.m_pName = reinterpret_cast<const char*>(pStart + m_pHeader->m_NamesOffset) + size_t{ Mesh.m_Name } * CgoHeader::kNameSize;
    }

    View.m_Vertices = GetVertices(Mesh);
    View.m_VertexCount = Mesh.m_VertexCount;
    View.m_VertexBytes = m_File.subspan(Mesh.m_VerticesOffset, size_t{ Mesh.m_VertexCount } * GetVertexSize(View.m_Vertices));
    View.m_Triangles = { reinterpret_cast<const CgoTriangle*>(pStart + Mesh.m_TrianglesOffset), Mesh.m_TriangleCount };
    View.m_Bone = Mesh.m_Bone;
    View.m_PartGroup = Mesh.m_PartGroup;

    return View;
}

} // namespace cgl::collision
