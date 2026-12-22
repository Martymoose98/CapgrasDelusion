#include "libtp/gx/ResTexture.h"

#include <algorithm>
#include <cstring>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/xon/Bxon.h"

namespace tp::gx
{

/** @brief 0x140CE2D58 (read). */
static rhi::TextureType GetTextureType(TexDimension Dimension)
{
    switch (Dimension)
    {
    case TexDimension::Tex1D:
        return rhi::TextureType::Texture1D;
    case TexDimension::Tex2D:
        return rhi::TextureType::Texture2D;
    case TexDimension::Tex3D:
        return rhi::TextureType::Texture3D;
    case TexDimension::Cube:
        return rhi::TextureType::Cube;
    default:
        return rhi::TextureType::Unknown;
    }
}

void ResTexture::Init(void)
{
    const capgras::ByteRange Bytes(GetHeader().data(), GetHeader().size());

    if (xon::IsBxon(Bytes, GetHeader().data(), sizeof(tpGxTexHead)))
    {
        m_pHead = reinterpret_cast<const xon::BxonHeader*>(GetHeader().data())->GetPayload<tpGxTexHead>();
    }

    // Ours checks the header against its own bytes; retail takes it as it is.
    if (m_pHead == nullptr || !m_pHead->IsIntact(Bytes) || !GxCentral::GetInstance().CreateResTexture(*this))
    {
        capgras::Log("%s: no texture could be made of it", GetName());
        m_pHead = nullptr;
    }
}

void ResTexture::Release(void)
{
    GxCentral::GetInstance().Forget(*this);
    m_View.Reset();
    m_Texture.Reset();
    m_pHead = nullptr;
}

bool ResTexture::CreateTexture(rhi::Device& Device)
{
    const tpGxTexHead& Head = *m_pHead;

    if (Head.m_Kind >= 1 && Head.m_Kind <= 5)
    {
        capgras::NotBuilt(0x1407DC580, "textures of kind 1 to 5, whose pixels go along with the creation; copied like the others");
    }

    rhi::TextureDesc Desc;
    Desc.m_Type = GetTextureType(Head.m_Dimension);
    Desc.m_Flags = rhi::TextureFlag_ShaderResource;
    Desc.m_Width = Head.m_Width;
    Desc.m_Height = Head.m_Height;
    Desc.m_DepthOrArraySize = Head.m_Depth;
    Desc.m_MipCount = Head.m_MipCount;
    Desc.m_Format = Head.GetFormat();

    m_Texture = Device.CreateTexture(GetName(), Desc);
    m_View = m_Texture ? Device.CreateTextureView(*m_Texture) : rhi::RefPtr<rhi::TextureView>();

    return static_cast<bool>(m_View);
}

rhi::RefPtr<rhi::Texture> ResTexture::CopyToGpu(rhi::Device& Device, rhi::CommandList& Commands)
{
    if (!m_View)
    {
        return {};
    }

    rhi::TextureDesc Desc = m_Texture->GetDesc();
    Desc.m_Flags = rhi::TextureFlag_CopySource_maybe;
    Desc.m_Usage = rhi::TextureUsage::Upload;
    rhi::RefPtr<rhi::Texture> Upload = Device.CreateTexture("upload_texture", Desc);
    uint8_t* Target = Upload ? Upload->Map() : nullptr;

    if (Target == nullptr)
    {
        return {};
    }

    const tpGxTexHead::Subresource* Sources = m_pHead->m_Subresources.Get();
    const uint32_t Count = Upload->GetSubresourceCount();
    bool IsComplete = Count <= m_pHead->m_SubresourceCount;

    for (uint32_t Index = 0; IsComplete && Index < Count; ++Index)
    {
        const tpGxTexHead::Subresource& Source = Sources[Index];
        const rhi::SubresourceLayout& Layout = Upload->GetSubresourceLayout(Index);
        const size_t RowSize = static_cast<size_t>(std::min(Source.m_RowPitch, Layout.m_RowPitch));

        // Ours: the header was checked against its own size, this checks it against the bytes that are there.
        const uint64_t End = Source.m_Offset + Source.m_SlicePitch * Source.m_Depth;
        IsComplete = End <= GetData().size() && Source.m_RowCount == Layout.m_RowCount && Source.m_Depth == Layout.m_Depth;

        for (uint32_t Slice = 0; IsComplete && Slice < Layout.m_Depth; ++Slice)
        {
            const uint8_t* From = GetData().data() + Source.m_Offset + Source.m_SlicePitch * Slice;
            uint8_t* To = Target + Layout.m_Offset + Layout.m_SlicePitch * Slice;

            for (uint32_t Row = 0; Row < Layout.m_RowCount; ++Row)
            {
                memcpy(To + Layout.m_RowPitch * Row, From + Source.m_RowPitch * Row, RowSize);
            }
        }
    }

    Upload->Unmap();

    if (!IsComplete)
    {
        capgras::Log("%s: its subresources do not fit its data", GetName());
        return {};
    }

    for (uint32_t Index = 0; Index < Count; ++Index)
    {
        Commands.CopyTextureRegion(*m_Texture, Index, *Upload, Index);
    }

    return Upload;
}

} // namespace tp::gx
