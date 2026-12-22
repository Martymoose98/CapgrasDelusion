#pragma once

#include <cstdint>
#include <span>

#include "libtp/rhi/Resources.h"
#include "libtp/rhi/Shader.h"

namespace tp::rhi
{

/** @brief How a draw mixes with what is there. The four mixing ones are the UI's (0x1400642D0 to 0x140064370, read). */
enum class BlendMode : uint32_t
{
    Opaque,
    Alpha,
    Multiply,
    Add,
    Subtract,
};

/** @brief The fixed state of one target in Direct3D's own words; retail's has the same fields with its own numbers (0x1407A62F0, read). */
D3D11_RENDER_TARGET_BLEND_DESC GetBlendDesc(BlendMode Mode) noexcept;

/** @brief What a pipeline is made of: retail's description (496 bytes, read in 0x1407A5AD0), with Direct3D's own types where they do. */
struct PipelineDesc
{
    static constexpr uint32_t kMaxTargets = D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT;

    RefPtr<Shader> m_VertexShader;   // +0x08
    RefPtr<Shader> m_PixelShader;    // +0x10; none for a pass that only writes depth
    RefPtr<Shader> m_GeometryShader; // +0x18
    RefPtr<Shader> m_DomainShader;   // +0x20
    RefPtr<Shader> m_HullShader;     // +0x28

    std::span<const D3D11_INPUT_ELEMENT_DESC> m_InputElements; // count +0x1A8, elements +0x1B0; read during the call only

    BlendMode m_Blend = BlendMode::Opaque;                           // of all targets, unless m_TargetCount says otherwise
    uint32_t m_BlendTargetCount = 0;                                 // how many of these are set, each for its own target
    D3D11_RENDER_TARGET_BLEND_DESC m_BlendTargets[kMaxTargets] = {}; // +0x34
    bool m_bAlphaToCoverage = false;                                 // +0x170

    bool m_bDepthTest = false;                                           // +0x178
    bool m_bDepthWrite = false;                                          // +0x179
    D3D11_COMPARISON_FUNC m_DepthFunction = D3D11_COMPARISON_LESS_EQUAL; // +0x17C
    bool m_bStencil = false;                                             // +0x180
    uint8_t m_StencilReadMask = D3D11_DEFAULT_STENCIL_READ_MASK;         // +0x181
    uint8_t m_StencilWriteMask = D3D11_DEFAULT_STENCIL_WRITE_MASK;       // +0x182
    D3D11_DEPTH_STENCILOP_DESC m_FrontStencil = kNoStencil;              // +0x184
    D3D11_DEPTH_STENCILOP_DESC m_BackStencil = kNoStencil;               // +0x194

    D3D11_FILL_MODE m_FillMode = D3D11_FILL_SOLID; // +0x154
    D3D11_CULL_MODE m_CullMode = D3D11_CULL_NONE;  // +0x158
    bool m_bFrontCounterClockwise = false;         // +0x15C
    int32_t m_DepthBias = 0;                       // +0x160
    float m_DepthBiasClamp = 0.0f;                 // +0x164
    float m_SlopeScaledDepthBias = 0.0f;           // +0x168
    bool m_bDepthClip = true;                      // +0x16C
    bool m_bScissor = false;                       // retail's is always on, and every pass records its rectangles

    D3D11_PRIMITIVE_TOPOLOGY m_Topology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST; // +0x1B8

    // Behind it retail names the targets' formats, as Direct3D 12 wants them: how many +0x1C8, eight of them +0x1CC, the depth's +0x1EC.
    // Direct3D 11 has no use for them.

private:
    static constexpr D3D11_DEPTH_STENCILOP_DESC kNoStencil = { D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP,
                                                               D3D11_COMPARISON_ALWAYS };
};

/**
 * @brief Shaders and fixed state for a draw, or a compute shader for a dispatch. Class name from RTTI. Retail shares the state objects of
 * equal descriptions through PipelineStateManager; Direct3D does the same underneath.
 */
class PipelineState final : public ReferenceObject
{
public:
    /** @brief 0x1407A5AD0 (read). */
    bool Initialize(Device& Owner, const PipelineDesc& Desc);

    /** @brief For dispatches. Read at its use, 0x1407A76C0. */
    bool Initialize(Device& Owner, RefPtr<Shader> ComputeShader);

    /** @brief +0x430. */
    bool IsGraphics(void) const noexcept { return !m_ComputeShader; }

    ID3D11BlendState* GetBlendState(void) const noexcept { return m_BlendState.Get(); }
    ID3D11DepthStencilState* GetDepthStencilState(void) const noexcept { return m_DepthStencilState.Get(); }
    ID3D11RasterizerState* GetRasterizerState(void) const noexcept { return m_RasterizerState.Get(); }
    ID3D11InputLayout* GetInputLayout(void) const noexcept { return m_InputLayout.Get(); }
    D3D11_PRIMITIVE_TOPOLOGY GetTopology(void) const noexcept { return m_Topology; }

    /** @brief The shader of a stage; null when the pipeline has none. */
    const Shader* GetShader(StageMask Stage) const noexcept;

private:
    RefPtr<Shader> m_VertexShader;
    RefPtr<Shader> m_PixelShader;
    RefPtr<Shader> m_GeometryShader;
    RefPtr<Shader> m_DomainShader;
    RefPtr<Shader> m_HullShader;
    RefPtr<Shader> m_ComputeShader;
    Microsoft::WRL::ComPtr<ID3D11BlendState> m_BlendState;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_DepthStencilState;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_RasterizerState;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_InputLayout;
    D3D11_PRIMITIVE_TOPOLOGY m_Topology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
};

} // namespace tp::rhi
