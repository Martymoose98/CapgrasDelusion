#pragma once

#include <cstdint>
#include <span>

#include <d3d11_1.h>

namespace tp::rhi
{

class Buffer;
class Device;
class PipelineState;

/**
 * @brief What the replayed commands set, handed to Direct3D 11 only when a draw needs it and only where it changed. Class name from
 * RTTI. Retail also keeps unordered access views, vertex and index buffers and the other stages; ours sets the buffers directly.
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

    /** @brief 0x1407A76C0 (read). */
    void SetPipelineState(const PipelineState& State) noexcept { m_pNextState = &State; }

    /** @brief 0x1407A7440 (read). */
    void SetShaderResource(ID3D11ShaderResourceView* View, uint32_t Register, uint32_t Stages) noexcept;

    /** @brief Fills the buffer with one of its versions and binds it. 0x1407A7580 (read); retail binds with the next draw. */
    void SetConstantBuffer(Buffer& Source, uint32_t Version, uint32_t Register, uint32_t Stages);

    /** @brief 0x1407A7ED0 (read at its caller 0x1407A70C0, which knows only the pixel and compute stages). */
    void SetSampler(ID3D11SamplerState* State, uint32_t Register, uint32_t Stages);

    /** @brief 0x1407A7730, 0x1407A8260 and 0x1407A7B90 (read): pipeline, resources, targets. */
    void FlushForDraw(void);

    ID3D11DeviceContext& GetContext(void) const noexcept { return *m_pContext; }
    ID3DUserDefinedAnnotation& GetAnnotation(void) const noexcept { return *m_pAnnotation; }

private:
    static constexpr uint32_t kShaderResourceCount = 32; // a stage's registers in retail's arrays

    /** @brief One stage's resources: what is wanted and what Direct3D has. */
    struct StageResources
    {
        ID3D11ShaderResourceView* m_Wanted[kShaderResourceCount] = {};
        ID3D11ShaderResourceView* m_Bound[kShaderResourceCount] = {};
    };

    using SetShaderResources = void (STDMETHODCALLTYPE ID3D11DeviceContext::*)(UINT, UINT, ID3D11ShaderResourceView* const*);

    void FlushPipelineState(void);
    void FlushStage(StageResources& Stage, SetShaderResources Function);

    ID3D11DeviceContext* m_pContext = nullptr;
    ID3DUserDefinedAnnotation* m_pAnnotation = nullptr;
    const PipelineState* m_pState = nullptr;
    const PipelineState* m_pNextState = nullptr;
    StageResources m_Vertex;
    StageResources m_Pixel;
    ID3D11RenderTargetView* m_Targets[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
    uint32_t m_TargetCount = 0;
    ID3D11DepthStencilView* m_pDepth = nullptr;
    bool m_bTargetsDirty = false;
};

} // namespace tp::rhi
