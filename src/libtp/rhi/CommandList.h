#pragma once

#include <cstdint>
#include <memory>
#include <span>

#include "libtp/rhi/DescriptorSet.h"
#include "libtp/rhi/PipelineState.h"
#include "libtp/rhi/Resources.h"
#include "libtp/rhi/StateCache.h"

namespace tp::rhi
{

/** @brief What the numbers in a buffer are for (0x1407A6BE0, read). */
enum class IndirectKind : uint32_t
{
    Draw = 0,
    DrawIndexed = 1,
    Dispatch = 2,
};

/**
 * @brief Commands recorded on any thread and replayed later on the queue's. Class name from RTTI; the recording functions are plain
 * functions in retail too. A command is a node {links, replay function, data} cut from one block of memory (read).
 *
 * The recorded objects are not referenced: they must live until the list has been replayed.
 */
class CommandList final : public ReferenceObject
{
public:
    /** @brief 0x14079C8F0 (read). Retail's lists for passes get 0x100000 bytes. */
    explicit CommandList(uint32_t MemorySize) : m_Memory(std::make_unique<uint8_t[]>(MemorySize)), m_MemorySize(MemorySize) {}

    /** @brief Forgets the commands and starts the memory over. 0x14079C1D0 (read). */
    void Reset(void) noexcept;

    /** @brief 0x14079C220 and 0x14079C6C0 (the first read, the second inferred). Between the two, a second Begin is ignored. */
    void BeginRenderPass(const DrawLump& Targets);
    void EndRenderPass(void) noexcept { m_pRenderPass = nullptr; }

    /** @brief 0x14079D310 (read): the same state twice is recorded once. */
    void SetPipelineState(const PipelineState& State);

    /** @brief One command per element, for the stages of the pipeline set last. 0x14079CF90 (read). */
    void SetDescriptorSet(const DescriptorSet& Set);

    /** @brief Unbinds what the set has bound, so that it can be written again. 0x14079CCA0 (read). */
    void ResetDescriptorSet(const DescriptorSet& Set);

    /** @brief 0x14079D660 (read). */
    void SetViewports(std::span<const D3D11_VIEWPORT> Viewports);

    /** @brief For pipelines that cut the picture to them. 0x14079D370 (read). */
    void SetScissorRects(std::span<const D3D11_RECT> Rects);

    /** @brief 0x14079D420 (read). */
    void SetStencilReference(uint8_t Value);

    /** @brief Groups of threads of the compute pipeline. 0x14079C560 (read). */
    void Dispatch(uint32_t CountX, uint32_t CountY, uint32_t CountZ);

    /** @brief Draws or dispatches whose numbers are in a buffer, one after the other. 0x14079C800 (read). */
    void ExecuteIndirect(IndirectKind Kind, const Buffer& Arguments, uint32_t FirstByte = 0, uint32_t Stride = 0, uint32_t Count = 1);

    /** @brief 0x14079C650 (read). */
    void Draw(uint32_t VertexCount, uint32_t InstanceCount = 1, uint32_t FirstVertex = 0, uint32_t FirstInstance = 0);

    /** @brief Fills the buffer first if it has versions. 0x14079D470 (read); retail takes several slots in one call. */
    void SetVertexBuffer(const VertexBufferView& View, uint32_t Slot = 0);

    /** @brief Nothing in this slot: what is drawn reads zeros. Ours. */
    void ClearVertexBuffer(uint32_t Slot);

    /** @brief 0x14079D250 (read at its replay, 0x1407A6EB0). */
    void SetIndexBuffer(const IndexBufferView& View);

    /** @brief 0x14079C5D0 (read at its replay, 0x1407A6A70). */
    void DrawIndexed(uint32_t IndexCount, uint32_t FirstIndex = 0, int32_t BaseVertex = 0, uint32_t InstanceCount = 1);

    /** @brief All targets, or the depth, of a pass, before its draws. Ours: retail clears by drawing. */
    void ClearTarget(const DrawLump& Targets, const float (&Color)[4]);
    void ClearDepth(const DrawLump& Targets, float Depth);

    /**
     * @brief A box of a subresource, to a place in another one. In a block format it is at least one block wide and high. 0x14079C3D0
     * (read). From an upload texture, everything that was written into it since the last copy goes to Direct3D first, not the box alone.
     */
    void CopyTextureRegion(Texture& Target, uint32_t TargetSubresource, const TexelOffset& TargetPlace, Texture& Source,
                           uint32_t SourceSubresource, const TexelOffset& SourcePlace, const TexelExtent& Size);

    /** @brief A whole subresource, into one of the same size. Ours: retail gives the size. */
    void CopyTextureRegion(Texture& Target, uint32_t TargetSubresource, Texture& Source, uint32_t SourceSubresource);

    /** @brief A whole buffer or a whole texture, into one of the same kind and size. 0x14079C310 and 0x14079C370 (read). */
    void CopyBuffer(Buffer& Target, Buffer& Source);
    void CopyTexture(Texture& Target, Texture& Source);

    /** @brief Copies what the GPU has written into the buffer's memory. 0x14079CBB0 (read). */
    void ReadBuffer(Buffer& Source);

    /** @brief The same for a readback texture, which something has been copied into. 0x14079CC00 (read). */
    void ReadTexture(Texture& Source);

    /** @brief A named range in frame captures. 0x14079CAE0 and 0x14079CA80 (read). Name must outlive the replay. */
    void BeginEvent(const wchar_t* Name);
    void EndEvent(void);

    /** @brief Runs every command in order. The inner loop of 0x14079F6F0 (read). */
    void Replay(StateCache& Cache) const;

    /** @brief The draws and dispatches, which the queue counts to decide whether a frame is big (+0xD0, read). */
    uint32_t GetCommandCount(void) const noexcept { return m_CommandCount; }

private:
    struct Node
    {
        Node* m_pNext = nullptr;
        void (*m_pReplay)(const void* Data, StateCache& Cache) = nullptr;
        const void* m_pData = nullptr;
    };

    /** @brief Bytes from the block, or null when it is full. Ours checks; retail writes past the end. */
    void* Allocate(size_t Size) noexcept;

    /** @brief Appends a command whose data is a T with a Replay(StateCache&) of its own. */
    template <typename T>
    void Record(const T& Command);

    std::unique_ptr<uint8_t[]> m_Memory;
    size_t m_MemorySize;
    size_t m_MemoryUsed = 0;
    Node* m_pFirst = nullptr;
    Node* m_pLast = nullptr;
    const DrawLump* m_pRenderPass = nullptr;
    const PipelineState* m_pPipelineState = nullptr;
    uint32_t m_CommandCount = 0;
};

} // namespace tp::rhi
