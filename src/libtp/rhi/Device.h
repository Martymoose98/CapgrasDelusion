#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <utility>

#include <d3d11_1.h>
#include <dxgi1_4.h>
#include <wrl/client.h>

#include "libtp/rhi/CommandList.h"
#include "libtp/rhi/CommandQueue.h"
#include "libtp/rhi/Resources.h"
#include "libtp/rhi/Swapchain.h"

namespace tp::rhi
{

/**
 * @brief Direct3D 11 behind libtp's Direct3D 12 shaped interface. Class name from RTTI. Retail's Create functions sit on a second
 * interface (tp::rhi::IFactory) and return 0, -1, -2 or -3; ours return the object or null and write the reason to the log.
 */
class Device
{
public:
    Device(void) = default;
    ~Device(void);

    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;

    /**
     * @brief The first adapter (WARP without one), the device, its queue. 0x1407AA520 (read).
     * @param Debug turns on Direct3D's own checks and, at the end, its list of objects still alive. Ours.
     */
    bool Initialize(bool Debug);

    RefPtr<Texture> CreateTexture(const char* Name, const TextureDesc& Desc) { return Create<Texture>(ObjectName(Name), Desc); }
    RefPtr<TextureView> CreateTextureView(Texture& Source, const ViewRange& Range = {}) { return Create<TextureView>(Source, Range); }
    RefPtr<RenderTargetView> CreateRenderTargetView(Texture& Target, Format ViewFormat = Format::Unknown, const ViewRange& Range = {})
    {
        return Create<RenderTargetView>(Target, ViewFormat, Range);
    }
    RefPtr<DepthStencilView> CreateDepthStencilView(Texture& Target, const ViewRange& Range = {})
    {
        return Create<DepthStencilView>(Target, Range);
    }
    RefPtr<UnorderedAccessView> CreateUnorderedAccessView(Texture& Target, uint32_t Mip = 0)
    {
        return Create<UnorderedAccessView>(Target, Mip);
    }
    RefPtr<UnorderedAccessView> CreateUnorderedAccessView(Buffer& Target) { return Create<UnorderedAccessView>(Target); }
    RefPtr<BufferView> CreateBufferView(Buffer& Source) { return Create<BufferView>(Source); }
    RefPtr<Buffer> CreateBuffer(const BufferDesc& Desc) { return Create<Buffer>(Desc); }
    RefPtr<ConstantBufferView> CreateConstantBufferView(Buffer& Source, uint32_t Version)
    {
        return Create<ConstantBufferView>(Source, Version);
    }
    RefPtr<VertexBufferView> CreateVertexBufferView(Buffer& Source, uint32_t Version, uint32_t Stride)
    {
        return Create<VertexBufferView>(Source, Version, Stride);
    }
    RefPtr<IndexBufferView> CreateIndexBufferView(Buffer& Source, uint32_t Version, uint32_t IndexSize)
    {
        return Create<IndexBufferView>(Source, Version, IndexSize);
    }
    RefPtr<Sampler> CreateSampler(const SamplerDesc& Desc) { return Create<Sampler>(Desc); }
    RefPtr<Shader> CreateShader(StageMask Stage, std::span<const uint8_t> Bytecode, Shader::SamplerNames Samplers = {})
    {
        return Create<Shader>(Stage, Bytecode, std::move(Samplers));
    }
    RefPtr<PipelineState> CreatePipelineState(const PipelineDesc& Desc) { return Create<PipelineState>(Desc); }
    RefPtr<PipelineState> CreatePipelineState(RefPtr<Shader> ComputeShader) { return Create<PipelineState>(std::move(ComputeShader)); }
    RefPtr<CommandList> CreateCommandList(uint32_t MemorySize) { return RefPtr<CommandList>::Adopt(new CommandList(MemorySize)); }
    RefPtr<Swapchain> CreateSwapchain(const char* Name, const SwapchainDesc& Desc) { return Create<Swapchain>(ObjectName(Name), Desc); }

    /** @brief Slots 24, 27 and 28 of the vtable; all forward to the one queue (read). */
    void ExecuteCommandList(CommandList& List) { m_Queue->ExecuteCommandList(List); }
    void KickQueue(void) { m_Queue->Kick(); }
    void WaitIdle(void) { m_Queue->WaitIdle(); }
    int64_t GetGpuTimeUs(void) const noexcept { return m_Queue->GetGpuTimeUs(); }
    void SetEventTimer(EventTimer* Timer) noexcept { m_Queue->SetEventTimer(Timer); }
    void SetBindingAudit(BindingAudit* Audit) noexcept { m_Queue->SetBindingAudit(Audit); }

    ID3D11Device& GetDirect3D(void) const noexcept { return *m_Device.Get(); }
    ID3D11DeviceContext& GetImmediateContext(void) const noexcept { return *m_ImmediateContext.Get(); }
    ID3DUserDefinedAnnotation* GetAnnotation(void) const noexcept { return m_Annotation.Get(); }
    IDXGIFactory& GetFactory(void) const noexcept { return *m_Factory.Get(); }

    /** @brief The graphics card, for people. Ours. */
    std::wstring GetAdapterName(void) const;

    /** @brief The name Direct3D shows in its messages and in frame captures. */
    void SetDebugName(ID3D11DeviceChild& Object, const ObjectName& Name) const;

    /** @brief How many errors, corruptions and warnings the debug layer has written so far; each new one goes to the log. Ours. */
    uint32_t ReportDebugMessages(void);

private:
    template <typename T, typename... Arguments>
    RefPtr<T> Create(Arguments&&... Values)
    {
        RefPtr<T> Object = RefPtr<T>::Adopt(new T());

        return Object->Initialize(*this, std::forward<Arguments>(Values)...) ? Object : RefPtr<T>();
    }

    Microsoft::WRL::ComPtr<IDXGIFactory> m_Factory;
    Microsoft::WRL::ComPtr<IDXGIAdapter> m_Adapter;
    Microsoft::WRL::ComPtr<ID3D11Device> m_Device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_ImmediateContext;
    Microsoft::WRL::ComPtr<ID3DUserDefinedAnnotation> m_Annotation;
    Microsoft::WRL::ComPtr<ID3D11InfoQueue> m_InfoQueue;
    std::unique_ptr<CommandQueue> m_Queue;
    uint32_t m_DebugMessageCount = 0;
};

} // namespace tp::rhi
