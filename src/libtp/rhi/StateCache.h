#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include <d3d11_1.h>

namespace tp::rhi
{

class Buffer;
class Device;
class BindingAudit;
class EventTimer;
class PipelineState;
class ShaderResourceView;

/**
 * @brief What the replayed commands set, handed to Direct3D 11 only when a draw or a dispatch needs it and only where it changed. Class
 * name from RTTI; the six stages lie in the order of StageMask's bits, as in retail's arrays.
 */
class StateCache
{
public:
    /** @brief 0x1407A73D0 (read). */
    void Initialize(Device& Owner);

    /** @brief Clears the context and forgets everything; the queue calls it before each list. 0x1407A71E0 (read). */
    void Reset(void);

    /** @brief 0x1407A7A40 (read). */
    void SetRenderTargets(std::span<ID3D11RenderTargetView* const> Targets, ID3D11DepthStencilView* Depth);

    /** @brief A pipeline for draws waits for the next one, a compute shader is set at once. 0x1407A76C0 (read). */
    void SetPipelineState(const PipelineState& State);

    /** @brief The reference of the stencil test. 0x1407A7020 (read). */
    void SetStencilReference(uint8_t Value) noexcept;

    /** @brief Null unbinds. Buffers: 0x1407A7440, and 0x1407A7510 for compute; textures: 0x1407A7DA0 and 0x1407A7E30 (read). */
    void SetShaderResource(const ShaderResourceView* View, uint32_t Register, uint32_t Stages);

    /** @brief Fills the buffer with one of its versions. Null unbinds. 0x1407A7580, and 0x1407A7650 for compute (read). */
    void SetConstantBuffer(Buffer* Source, uint32_t Version, uint32_t Register, uint32_t Stages);

    /** @brief 0x1407A7CE0, and 0x1407A7D70 for compute (read). */
    void SetSampler(ID3D11SamplerState* State, uint32_t Register, uint32_t Stages) noexcept;

    /** @brief For compute shaders 0x1407A7E60, for pixel shaders 0x1407A7ED0 (read). */
    void SetUnorderedAccess(ID3D11UnorderedAccessView* View, uint32_t Register, uint32_t Stages) noexcept;

    /** @brief 0x1407A7730, 0x1407A8260 and 0x1407A7B90 (read): pipeline, resources, targets. */
    void FlushForDraw(void);

    /** @brief 0x1407A7F50 (read). */
    void FlushForDispatch(void);

    /** @brief A named range, for frame captures and for the timer, if there is one. */
    void BeginEvent(const wchar_t* Name);
    void EndEvent(void);

    /** @brief Around a command that waits until the GPU is done with all before it, for the timer. Ours. */
    void BeginReadBack(void);
    void EndReadBack(void);

    /** @brief Null for none. Ours. */
    void SetTimer(EventTimer* Timer) noexcept { m_pTimer = Timer; }
    void SetAudit(BindingAudit* Audit) noexcept { m_pAudit = Audit; }

    /** @brief The next draw has no vertices for this slot, for the audit. Ours. */
    void NoteEmptySlot(uint32_t Slot);

    ID3D11DeviceContext& GetContext(void) const noexcept { return *m_pContext; }

private:
    static constexpr uint32_t kStageCount = 6;
    static constexpr uint32_t kComputeStage = 5;
    static constexpr uint32_t kGraphicsStageCount = 5;

    /** @brief The registers of one kind and stage: what is wanted and what Direct3D has. */
    template <typename T, size_t Count>
    struct Registers
    {
        std::array<T*, Count> m_Wanted = {};
        std::array<T*, Count> m_Bound = {};
        bool m_bDirty = false;

        void Set(uint32_t Register, T* Object) noexcept
        {
            if (Register < Count)
            {
                m_Wanted[Register] = Object;
                m_bDirty = true;
            }
        }
    };

    template <typename T>
    using SetFunction = void (STDMETHODCALLTYPE ID3D11DeviceContext::*)(UINT, UINT, T* const*);

    void FlushPipelineState(void);
    void FlushStage(uint32_t Stage);
    void FlushComputeOutputs(void);
    void FlushTargets(void);

    /** @brief Nobody reads a picture any more that is about to be written. @return whether one of the first StageCount stages did. */
    bool StopReading(ID3D11View* Target, uint32_t StageCount = kStageCount);

    /** @brief One call per register that changed, as 0x1407A8260 does (read). */
    template <typename T, size_t Count>
    void Flush(Registers<T, Count>& Table, SetFunction<T> Function);

    template <typename T, size_t Count>
    static void SetStages(std::array<Registers<T, Count>, kStageCount>& Tables, uint32_t Stages, uint32_t Register, T* Object) noexcept;

    ID3D11DeviceContext* m_pContext = nullptr;
    ID3DUserDefinedAnnotation* m_pAnnotation = nullptr;
    EventTimer* m_pTimer = nullptr;
    BindingAudit* m_pAudit = nullptr;

    const PipelineState* m_pState = nullptr;     // +0x30
    const PipelineState* m_pNextState = nullptr; // +0x38
    ID3D11ComputeShader* m_pComputeShader = nullptr;
    const PipelineState* m_pComputeState = nullptr; // for the audit alone
    uint8_t m_StencilReference = 0; // +0x2534
    bool m_bStencilReferenceDirty = false;

    std::array<Registers<ID3D11Buffer, D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT>, kStageCount> m_Constants; // +0x70
    std::array<Registers<ID3D11ShaderResourceView, 32>, kStageCount> m_Resources;                                    // +0x5B8
    std::array<Registers<ID3D11SamplerState, D3D11_COMMONSHADER_SAMPLER_SLOT_COUNT>, kStageCount> m_Samplers;        // +0x1DC8
    Registers<ID3D11UnorderedAccessView, D3D11_PS_CS_UAV_REGISTER_COUNT> m_ComputeOutputs;                           // +0x16C0, 32 of them
    Registers<ID3D11UnorderedAccessView, D3D11_PS_CS_UAV_REGISTER_COUNT> m_PixelOutputs;                             // +0x18C0

    ID3D11RenderTargetView* m_Targets[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {}; // +0x24D8
    uint32_t m_TargetCount = 0;                                                      // +0x2520
    ID3D11DepthStencilView* m_pDepth = nullptr;                                      // +0x2518
    bool m_bTargetsDirty = false;                                                    // +0x253D
};

} // namespace tp::rhi
