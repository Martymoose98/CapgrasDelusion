#include "libtp/rhi/CommandList.h"

#include <algorithm>
#include <new>
#include <type_traits>

#include "capgras/Log.h"

namespace tp::rhi
{

// ---- The commands: what is recorded, and what its replay does ------------------------------------------------------

struct SetRenderTargetsCommand // 0x1407A6F30
{
    uint32_t m_Count;
    ID3D11RenderTargetView* m_Targets[DrawLump::kMaxTargets];
    ID3D11DepthStencilView* m_pDepth;

    void Replay(StateCache& Cache) const { Cache.SetRenderTargets({ m_Targets, m_Count }, m_pDepth); }
};

struct SetPipelineStateCommand // 0x1407A6F20
{
    const PipelineState* m_pState;

    void Replay(StateCache& Cache) const { Cache.SetPipelineState(*m_pState); }
};

struct SetStencilReferenceCommand // 0x1407A7020
{
    uint8_t m_Value;

    void Replay(StateCache& Cache) const { Cache.SetStencilReference(m_Value); }
};

struct SetShaderResourceCommand // 0x1407A6E70 for a buffer, 0x1407A7040 for a texture
{
    const ShaderResourceView* m_pView; // null: nothing
    uint32_t m_Register;
    uint32_t m_Stages;

    void Replay(StateCache& Cache) const { Cache.SetShaderResource(m_pView, m_Register, m_Stages); }
};

struct SetConstantBufferCommand // 0x1407A6E90
{
    Buffer* m_pBuffer; // null: nothing
    uint32_t m_Version;
    uint32_t m_Register;
    uint32_t m_Stages;

    void Replay(StateCache& Cache) const { Cache.SetConstantBuffer(m_pBuffer, m_Version, m_Register, m_Stages); }
};

struct SetSamplerCommand // in 0x1407A7040, with the texture
{
    ID3D11SamplerState* m_pState;
    uint32_t m_Register;
    uint32_t m_Stages;

    void Replay(StateCache& Cache) const { Cache.SetSampler(m_pState, m_Register, m_Stages); }
};

struct SetUnorderedAccessCommand // 0x1407A70C0
{
    ID3D11UnorderedAccessView* m_pView;
    uint32_t m_Register;
    uint32_t m_Stages;

    void Replay(StateCache& Cache) const { Cache.SetUnorderedAccess(m_pView, m_Register, m_Stages); }
};

struct SetViewportsCommand // 0x1407A71B0
{
    uint32_t m_Count;
    const D3D11_VIEWPORT* m_pViewports;

    void Replay(StateCache& Cache) const { Cache.GetContext().RSSetViewports(m_Count, m_pViewports); }
};

struct SetScissorRectsCommand // 0x1407A6FF0
{
    uint32_t m_Count;
    const D3D11_RECT* m_pRects;

    void Replay(StateCache& Cache) const { Cache.GetContext().RSSetScissorRects(m_Count, m_pRects); }
};

struct DispatchCommand // 0x1407A6A30
{
    uint32_t m_CountX;
    uint32_t m_CountY;
    uint32_t m_CountZ;

    void Replay(StateCache& Cache) const
    {
        Cache.FlushForDispatch();
        Cache.GetContext().Dispatch(m_CountX, m_CountY, m_CountZ);
    }
};

struct ExecuteIndirectCommand // 0x1407A6BE0
{
    IndirectKind m_Kind;
    const Buffer* m_pArguments;
    uint32_t m_FirstByte;
    uint32_t m_Stride;
    uint32_t m_Count;

    void Replay(StateCache& Cache) const
    {
        m_Kind == IndirectKind::Dispatch ? Cache.FlushForDispatch() : Cache.FlushForDraw();

        for (uint32_t Index = 0; Index < m_Count; ++Index)
        {
            const UINT Offset = m_FirstByte + m_Stride * Index;

            switch (m_Kind)
            {
            case IndirectKind::Draw:
                Cache.GetContext().DrawInstancedIndirect(m_pArguments->GetBuffer(), Offset);
                break;
            case IndirectKind::DrawIndexed:
                Cache.GetContext().DrawIndexedInstancedIndirect(m_pArguments->GetBuffer(), Offset);
                break;
            case IndirectKind::Dispatch:
                Cache.GetContext().DispatchIndirect(m_pArguments->GetBuffer(), Offset);
                break;
            }
        }
    }
};

struct DrawCommand // 0x1407A6B10
{
    uint32_t m_VertexCount;
    uint32_t m_InstanceCount;
    uint32_t m_FirstVertex;
    uint32_t m_FirstInstance;

    void Replay(StateCache& Cache) const
    {
        Cache.FlushForDraw();

        if (m_FirstInstance != 0 || m_InstanceCount > 1)
        {
            Cache.GetContext().DrawInstanced(m_VertexCount, m_InstanceCount, m_FirstVertex, m_FirstInstance);
        }
        else
        {
            Cache.GetContext().Draw(m_VertexCount, m_FirstVertex);
        }
    }
};

struct SetVertexBufferCommand // 0x1407A7100
{
    const VertexBufferView* m_pView;
    uint32_t m_Slot;

    void Replay(StateCache& Cache) const
    {
        const UINT Stride = m_pView->GetStride();
        const UINT Offset = 0;
        ID3D11Buffer* Source = m_pView->GetBuffer().GetBuffer();

        m_pView->GetBuffer().FlushVersion(Cache.GetContext(), m_pView->GetVersion());
        Cache.GetContext().IASetVertexBuffers(m_Slot, 1, &Source, &Stride, &Offset);
    }
};

/** @brief Ours: the shader reads zeros from this slot. */
struct ClearVertexBufferCommand
{
    uint32_t m_Slot;

    void Replay(StateCache& Cache) const
    {
        ID3D11Buffer* const pNone = nullptr;
        const UINT Nothing = 0;
        Cache.GetContext().IASetVertexBuffers(m_Slot, 1, &pNone, &Nothing, &Nothing);
        Cache.NoteEmptySlot(m_Slot);
    }
};

struct SetIndexBufferCommand // 0x1407A6EB0
{
    const IndexBufferView* m_pView;

    void Replay(StateCache& Cache) const
    {
        m_pView->GetBuffer().FlushVersion(Cache.GetContext(), m_pView->GetVersion());
        Cache.GetContext().IASetIndexBuffer(m_pView->GetBuffer().GetBuffer(), m_pView->GetFormat(), 0);
    }
};

struct DrawIndexedCommand // 0x1407A6A70
{
    uint32_t m_IndexCount;
    uint32_t m_FirstIndex;
    int32_t m_BaseVertex;
    uint32_t m_InstanceCount;

    void Replay(StateCache& Cache) const
    {
        Cache.FlushForDraw();

        if (m_InstanceCount > 1)
        {
            Cache.GetContext().DrawIndexedInstanced(m_IndexCount, m_InstanceCount, m_FirstIndex, m_BaseVertex, 0);
        }
        else
        {
            Cache.GetContext().DrawIndexed(m_IndexCount, m_FirstIndex, m_BaseVertex);
        }
    }
};

struct ClearTargetCommand // ours
{
    ID3D11RenderTargetView* m_pView;
    float m_Color[4];

    void Replay(StateCache& Cache) const { Cache.GetContext().ClearRenderTargetView(m_pView, m_Color); }
};

struct ClearDepthCommand // ours
{
    ID3D11DepthStencilView* m_pView;
    float m_Depth;

    void Replay(StateCache& Cache) const { Cache.GetContext().ClearDepthStencilView(m_pView, D3D11_CLEAR_DEPTH, m_Depth, 0); }
};

struct CopyTextureRegionCommand // 0x1407A6970
{
    Texture* m_pTarget;
    uint32_t m_TargetSubresource;
    TexelOffset m_TargetPlace;
    Texture* m_pSource;
    uint32_t m_SourceSubresource;
    bool m_bIsWhole; // ours
    D3D11_BOX m_Box; // if it is not

    void Replay(StateCache& Cache) const
    {
        ID3D11DeviceContext& Context = Cache.GetContext();
        m_pSource->FlushMapped(Context);
        Context.CopySubresourceRegion(m_pTarget->GetResource(), m_TargetSubresource, m_TargetPlace.m_X, m_TargetPlace.m_Y,
                                      m_TargetPlace.m_Z, m_pSource->GetResource(), m_SourceSubresource, m_bIsWhole ? nullptr : &m_Box);
    }
};

struct CopyResourceCommand // 0x1407A68D0 and 0x1407A6920
{
    ID3D11Resource* m_pTarget;
    ID3D11Resource* m_pSource;

    void Replay(StateCache& Cache) const { Cache.GetContext().CopyResource(m_pTarget, m_pSource); }
};

struct ReadBufferCommand // 0x1407A1F10
{
    Buffer* m_pSource;

    void Replay(StateCache& Cache) const
    {
        Cache.BeginReadBack();
        m_pSource->ReadBack(Cache.GetContext());
        Cache.EndReadBack();
    }
};

struct ReadTextureCommand // 0x1407A6E10
{
    Texture* m_pSource;

    void Replay(StateCache& Cache) const
    {
        Cache.BeginReadBack();
        m_pSource->ReadBack(Cache.GetContext());
        Cache.EndReadBack();
    }
};

struct BeginEventCommand // 0x1407A6D70
{
    const wchar_t* m_Name;

    void Replay(StateCache& Cache) const { Cache.BeginEvent(m_Name); }
};

struct EndEventCommand // 0x1407A6D60
{
    void Replay(StateCache& Cache) const { Cache.EndEvent(); }
};

// ---- Recording -----------------------------------------------------------------------------------------------------

void* CommandList::Allocate(size_t Size) noexcept
{
    static constexpr size_t kAlignment = alignof(std::max_align_t);

    const size_t Start = (m_MemoryUsed + kAlignment - 1) / kAlignment * kAlignment;

    if (Start + Size > m_MemorySize)
    {
        capgras::Log("a command list is full: %zu bytes", m_MemorySize);
        return nullptr;
    }

    m_MemoryUsed = Start + Size;

    return m_Memory.get() + Start;
}

template <typename T>
void CommandList::Record(const T& Command)
{
    static_assert(std::is_trivially_destructible_v<T>); // Reset runs no destructors

    void* NodeMemory = Allocate(sizeof(Node));
    void* DataMemory = Allocate(sizeof(T));

    if (NodeMemory == nullptr || DataMemory == nullptr)
    {
        return;
    }

    Node* Added = new (NodeMemory) Node();
    Added->m_pData = new (DataMemory) T(Command);
    Added->m_pReplay = [](const void* Data, StateCache& Cache) { static_cast<const T*>(Data)->Replay(Cache); };

    (m_pLast != nullptr ? m_pLast->m_pNext : m_pFirst) = Added;
    m_pLast = Added;
}

void CommandList::Reset(void) noexcept
{
    m_MemoryUsed = 0;
    m_pFirst = nullptr;
    m_pLast = nullptr;
    m_pRenderPass = nullptr;
    m_pPipelineState = nullptr;
    m_CommandCount = 0;
}

void CommandList::BeginRenderPass(const DrawLump& Targets)
{
    if (m_pRenderPass != nullptr)
    {
        return;
    }

    SetRenderTargetsCommand Command = {};

    for (const RefPtr<RenderTargetView>& Target : Targets.GetTargets())
    {
        Command.m_Targets[Command.m_Count++] = Target->GetView();
    }

    Command.m_pDepth = Targets.GetDepthView();

    Record(Command);
    m_pRenderPass = &Targets;
}

void CommandList::SetPipelineState(const PipelineState& State)
{
    if (m_pPipelineState != &State)
    {
        Record(SetPipelineStateCommand{ &State });
        m_pPipelineState = &State;
    }
}

/** @brief The stages for which an element of a set is bound: those of its shaders, or the compute stage for a compute pipeline. */
static uint32_t GetStages(const PipelineState* Pipeline, const DescriptorSet::Element& Element)
{
    return Pipeline != nullptr && !Pipeline->IsGraphics() ? static_cast<uint32_t>(StageMask_Compute) : Element.m_Stages;
}

void CommandList::SetDescriptorSet(const DescriptorSet& Set)
{
    for (const DescriptorSet::Element& Element : Set.GetElements())
    {
        const uint32_t Stages = GetStages(m_pPipelineState, Element);

        switch (Element.m_Type)
        {
        case DescriptorType::ShaderResource:
            Record(SetShaderResourceCommand{ Element.m_View.Get(), Element.m_Register, Stages });
            break;
        case DescriptorType::Sampler:
            Record(SetSamplerCommand{ Element.m_Sampler ? Element.m_Sampler->GetState() : nullptr, Element.m_Register, Stages });
            break;
        case DescriptorType::UnorderedAccess:
            Record(SetUnorderedAccessCommand{ Element.m_Output ? Element.m_Output->GetView() : nullptr, Element.m_Register, Stages });
            break;
        case DescriptorType::ConstantBuffer:
        {
            const ConstantBufferView* View = Element.m_Constants.Get();
            Record(SetConstantBufferCommand{ View != nullptr ? &View->GetBuffer() : nullptr, View != nullptr ? View->GetVersion() : 0,
                                             Element.m_Register, Stages });
            break;
        }
        }
    }
}

void CommandList::ResetDescriptorSet(const DescriptorSet& Set)
{
    for (const DescriptorSet::Element& Element : Set.GetElements())
    {
        const uint32_t Stages = GetStages(m_pPipelineState, Element);

        switch (Element.m_Type)
        {
        case DescriptorType::ShaderResource:
            Record(SetShaderResourceCommand{ nullptr, Element.m_Register, Stages });
            break;
        case DescriptorType::Sampler:
            Record(SetSamplerCommand{ nullptr, Element.m_Register, Stages });
            break;
        case DescriptorType::UnorderedAccess:
            Record(SetUnorderedAccessCommand{ nullptr, Element.m_Register, Stages });
            break;
        case DescriptorType::ConstantBuffer:
            Record(SetConstantBufferCommand{ nullptr, 0, Element.m_Register, Stages });
            break;
        }
    }
}

void CommandList::SetScissorRects(std::span<const D3D11_RECT> Rects)
{
    D3D11_RECT* Copy = static_cast<D3D11_RECT*>(Allocate(Rects.size_bytes()));

    if (Copy != nullptr)
    {
        std::copy(Rects.begin(), Rects.end(), Copy);
        Record(SetScissorRectsCommand{ static_cast<uint32_t>(Rects.size()), Copy });
    }
}

void CommandList::SetStencilReference(uint8_t Value)
{
    Record(SetStencilReferenceCommand{ Value });
}

void CommandList::Dispatch(uint32_t CountX, uint32_t CountY, uint32_t CountZ)
{
    Record(DispatchCommand{ CountX, CountY, CountZ });
    ++m_CommandCount;
}

void CommandList::ExecuteIndirect(IndirectKind Kind, const Buffer& Arguments, uint32_t FirstByte, uint32_t Stride, uint32_t Count)
{
    Record(ExecuteIndirectCommand{ Kind, &Arguments, FirstByte, Stride, Count });
    ++m_CommandCount;
}

void CommandList::SetViewports(std::span<const D3D11_VIEWPORT> Viewports)
{
    D3D11_VIEWPORT* Copy = static_cast<D3D11_VIEWPORT*>(Allocate(Viewports.size_bytes()));

    if (Copy != nullptr)
    {
        std::copy(Viewports.begin(), Viewports.end(), Copy);
        Record(SetViewportsCommand{ static_cast<uint32_t>(Viewports.size()), Copy });
    }
}

void CommandList::Draw(uint32_t VertexCount, uint32_t InstanceCount, uint32_t FirstVertex, uint32_t FirstInstance)
{
    Record(DrawCommand{ VertexCount, InstanceCount, FirstVertex, FirstInstance });
    ++m_CommandCount;
}

void CommandList::SetVertexBuffer(const VertexBufferView& View, uint32_t Slot)
{
    Record(SetVertexBufferCommand{ &View, Slot });
}

void CommandList::ClearVertexBuffer(uint32_t Slot)
{
    Record(ClearVertexBufferCommand{ Slot });
}

void CommandList::SetIndexBuffer(const IndexBufferView& View)
{
    Record(SetIndexBufferCommand{ &View });
}

void CommandList::DrawIndexed(uint32_t IndexCount, uint32_t FirstIndex, int32_t BaseVertex, uint32_t InstanceCount)
{
    Record(DrawIndexedCommand{ IndexCount, FirstIndex, BaseVertex, InstanceCount });
    ++m_CommandCount;
}

void CommandList::ClearTarget(const DrawLump& Targets, const float (&Color)[4])
{
    for (const RefPtr<RenderTargetView>& Target : Targets.GetTargets())
    {
        Record(ClearTargetCommand{ Target->GetView(), { Color[0], Color[1], Color[2], Color[3] } });
    }
}

void CommandList::ClearDepth(const DrawLump& Targets, float Depth)
{
    if (Targets.GetDepthView() != nullptr)
    {
        Record(ClearDepthCommand{ Targets.GetDepthView(), Depth });
    }
}

void CommandList::CopyTextureRegion(Texture& Target, uint32_t TargetSubresource, Texture& Source, uint32_t SourceSubresource)
{
    Record(CopyTextureRegionCommand{ &Target, TargetSubresource, {}, &Source, SourceSubresource, true, {} });
}

void CommandList::CopyTextureRegion(Texture& Target, uint32_t TargetSubresource, const TexelOffset& TargetPlace, Texture& Source,
                                    uint32_t SourceSubresource, const TexelOffset& SourcePlace, const TexelExtent& Size)
{
    const uint32_t Least = GetFormatLayout(GetDxgiFormat(Source.GetDesc().m_Format)).m_BlockSize;

    D3D11_BOX Box;
    Box.left = SourcePlace.m_X;
    Box.top = SourcePlace.m_Y;
    Box.front = SourcePlace.m_Z;
    Box.right = SourcePlace.m_X + std::max(Size.m_Width, Least);
    Box.bottom = SourcePlace.m_Y + std::max(Size.m_Height, Least);
    Box.back = SourcePlace.m_Z + Size.m_Depth;

    Record(CopyTextureRegionCommand{ &Target, TargetSubresource, TargetPlace, &Source, SourceSubresource, false, Box });
}

void CommandList::CopyBuffer(Buffer& Target, Buffer& Source)
{
    Record(CopyResourceCommand{ Target.GetBuffer(), Source.GetBuffer() });
}

void CommandList::CopyTexture(Texture& Target, Texture& Source)
{
    Record(CopyResourceCommand{ Target.GetResource(), Source.GetResource() });
}

void CommandList::ReadBuffer(Buffer& Source)
{
    Record(ReadBufferCommand{ &Source });
}

void CommandList::ReadTexture(Texture& Source)
{
    Record(ReadTextureCommand{ &Source });
}

void CommandList::BeginEvent(const wchar_t* Name)
{
    Record(BeginEventCommand{ Name });
}

void CommandList::EndEvent(void)
{
    Record(EndEventCommand{});
}

void CommandList::Replay(StateCache& Cache) const
{
    for (const Node* Command = m_pFirst; Command != nullptr; Command = Command->m_pNext)
    {
        Command->m_pReplay(Command->m_pData, Cache);
    }
}

} // namespace tp::rhi
