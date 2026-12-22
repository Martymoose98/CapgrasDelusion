#pragma once

#include <cstdint>
#include <memory>
#include <span>

#include "libtp/rhi/Resources.h"
#include "libtp/rhi/StateCache.h"

namespace tp::rhi
{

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

    /** @brief One command per element. 0x14079CF90 (read). */
    void SetDescriptorSet(const DescriptorSet& Set);

    /** @brief 0x14079D660 (read). */
    void SetViewports(std::span<const D3D11_VIEWPORT> Viewports);

    /** @brief 0x14079C650 (read). */
    void Draw(uint32_t VertexCount, uint32_t InstanceCount = 1, uint32_t FirstVertex = 0, uint32_t FirstInstance = 0);

    /** @brief Fills the buffer first if it has versions. 0x14079D470 (read); retail takes several slots in one call. */
    void SetVertexBuffer(const VertexBufferView& View, uint32_t Slot = 0);

    /** @brief 0x14079D250 (read at its replay, 0x1407A6EB0). */
    void SetIndexBuffer(const IndexBufferView& View);

    /** @brief 0x14079C5D0 (read at its replay, 0x1407A6A70). */
    void DrawIndexed(uint32_t IndexCount, uint32_t FirstIndex = 0, int32_t BaseVertex = 0, uint32_t InstanceCount = 1);

    /** @brief The first target and the depth of a pass, before its draws. Ours: retail clears by drawing. */
    void ClearTarget(const DrawLump& Targets, const float (&Color)[4]);
    void ClearDepth(const DrawLump& Targets, float Depth);

    /** @brief A whole subresource. 0x14079C3D0 (read); retail also takes a target position and a source box. */
    void CopyTextureRegion(Texture& Target, uint32_t TargetSubresource, Texture& Source, uint32_t SourceSubresource);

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
