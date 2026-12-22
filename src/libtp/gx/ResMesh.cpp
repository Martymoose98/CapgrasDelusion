#include "libtp/gx/ResMesh.h"

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/xon/Bxon.h"

namespace tp::gx
{

const rhi::VertexBufferView* ResMesh::ShapeBuffers::Find(MeshSemantic Semantic, uint32_t SemanticIndex) const noexcept
{
    for (const Attribute& Entry : m_Attributes)
    {
        if (Entry.m_Semantic == Semantic && Entry.m_SemanticIndex == SemanticIndex)
        {
            return Entry.m_View.Get();
        }
    }

    return nullptr;
}

void ResMesh::Init(void)
{
    const capgras::ByteRange Bytes(GetHeader().data(), GetHeader().size());

    if (xon::IsBxon(Bytes, GetHeader().data(), sizeof(tpGxMeshHead)))
    {
        m_pHead = reinterpret_cast<const xon::BxonHeader*>(GetHeader().data())->GetPayload<tpGxMeshHead>();
    }

    // Ours checks the header against its own bytes and the indices against the vertices; retail takes both as they are.
    if (m_pHead == nullptr || !m_pHead->IsIntact(Bytes) || !m_pHead->FitsData(GetData()) || !GxCentral::GetInstance().CreateResMesh(*this))
    {
        capgras::Log("%s: no mesh could be made of it", GetName());
        m_Shapes.clear();
        m_pHead = nullptr;
    }
}

void ResMesh::Release(void)
{
    m_Shapes.clear();
    m_pHead = nullptr;
}

bool ResMesh::CreateBuffers(rhi::Device& Device)
{
    m_Shapes.resize(m_pHead->m_ShapeCount);

    for (uint32_t Index = 0; Index < m_pHead->m_ShapeCount; ++Index)
    {
        if (!CreateShape(Device, m_pHead->GetShapes()[Index], m_Shapes[Index]))
        {
            return false;
        }
    }

    return true;
}

bool ResMesh::CreateShape(rhi::Device& Device, const tpGxMeshHead::Shape& Source, ShapeBuffers& Target) const
{
    // Ours: retail asks Direct3D for buffers of no bytes and gives the mesh up.
    if (Source.m_VertexCount == 0 || Source.m_IndexCount == 0)
    {
        return true;
    }

    const uint8_t* Vertices = GetData().data() + m_pHead->GetVertexDataOffset();
    const uint8_t* Indices = GetData().data() + m_pHead->GetIndexDataOffset();

    for (const tpGxMeshHead::Stream& Stream : tpGxMeshHead::GetStreams(Source))
    {
        rhi::BufferDesc Desc;
        Desc.m_Kind = rhi::BufferKind::Vertex;
        Desc.m_Size = Source.m_VertexCount * Stream.m_Stride;
        Desc.m_pInitialData = Vertices + Stream.m_Offset;

        const rhi::RefPtr<rhi::Buffer> Buffer = Device.CreateBuffer(Desc);

        Attribute Added;
        Added.m_Semantic = Stream.m_Semantic;
        Added.m_SemanticIndex = Stream.m_SemanticIndex;
        Added.m_View = Buffer ? Device.CreateVertexBufferView(*Buffer, 0, Stream.m_Stride) : rhi::RefPtr<rhi::VertexBufferView>();

        if (!Added.m_View)
        {
            return false;
        }

        Target.m_Attributes.push_back(std::move(Added));
    }

    rhi::BufferDesc Desc;
    Desc.m_Kind = rhi::BufferKind::Index;
    Desc.m_Size = Source.m_IndexCount * Source.m_IndexSize;
    Desc.m_pInitialData = Indices + Source.m_IndexOffset;

    const rhi::RefPtr<rhi::Buffer> Buffer = Device.CreateBuffer(Desc);
    Target.m_Indices = Buffer ? Device.CreateIndexBufferView(*Buffer, 0, Source.m_IndexSize) : rhi::RefPtr<rhi::IndexBufferView>();

    return static_cast<bool>(Target.m_Indices);
}

} // namespace tp::gx
