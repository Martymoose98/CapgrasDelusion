#include "libtp/rhi/Device.h"

#include <cstring>
#include <iterator>
#include <vector>

#include "capgras/Log.h"

namespace tp::rhi
{

static constexpr uint32_t kQueueCapacity = 256; // ours: retail adds up three counts of its settings

bool Device::Initialize(bool Debug)
{
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&m_Factory))))
    {
        capgras::Log("no DXGI factory");
        return false;
    }

    D3D_DRIVER_TYPE DriverType = D3D_DRIVER_TYPE_UNKNOWN;

    if (FAILED(m_Factory->EnumAdapters(0, &m_Adapter)))
    {
        m_Adapter.Reset();
        DriverType = D3D_DRIVER_TYPE_WARP;
    }

    static constexpr D3D_FEATURE_LEVEL kFeatureLevels[] = { // 0x140CD6A90
        D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0,
        D3D_FEATURE_LEVEL_9_3,  D3D_FEATURE_LEVEL_9_2,  D3D_FEATURE_LEVEL_9_1,
    };

    const UINT Flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT | (Debug ? D3D11_CREATE_DEVICE_DEBUG : 0);
    const HRESULT Result = D3D11CreateDevice(m_Adapter.Get(), DriverType, nullptr, Flags, kFeatureLevels,
                                             static_cast<UINT>(std::size(kFeatureLevels)), D3D11_SDK_VERSION, &m_Device, nullptr,
                                             &m_ImmediateContext);

    if (FAILED(Result) || FAILED(m_ImmediateContext.As(&m_Annotation)))
    {
        capgras::Log("no Direct3D 11 device: 0x%08lX", Result);
        return false;
    }

    if (Debug)
    {
        m_Device.As(&m_InfoQueue);
    }

    m_Queue = std::make_unique<CommandQueue>();

    if (!m_Queue->Initialize(*this, kQueueCapacity))
    {
        return false;
    }

    capgras::NotBuilt(0x1407AA520, "the device's five built-in shaders (clear, generate mips, resolve) and its garbage collector thread");

    return true;
}

/** @brief 0x1407AAC70 (read): the queue first, then Direct3D's objects in the reverse order of their making. */
Device::~Device(void)
{
    m_Queue.reset();

    if (m_InfoQueue == nullptr)
    {
        return;
    }

    m_ImmediateContext->ClearState();
    m_ImmediateContext->Flush();
    m_Annotation.Reset();
    m_ImmediateContext.Reset();
    ReportDebugMessages();

    // The device, its debug interfaces and nothing else should be alive now.
    Microsoft::WRL::ComPtr<ID3D11Debug> Debug;

    if (SUCCEEDED(m_Device.As(&Debug)))
    {
        const uint64_t Before = m_InfoQueue->GetNumStoredMessages();
        Debug->ReportLiveDeviceObjects(D3D11_RLDO_DETAIL | D3D11_RLDO_IGNORE_INTERNAL);
        const uint64_t Lines = m_InfoQueue->GetNumStoredMessages() - Before;
        uint64_t Leaks = 0;

        for (uint64_t Index = Before; Index < Before + Lines; ++Index)
        {
            SIZE_T Size = 0;
            m_InfoQueue->GetMessage(Index, nullptr, &Size);
            std::vector<uint8_t> Bytes(Size);
            D3D11_MESSAGE* Message = reinterpret_cast<D3D11_MESSAGE*>(Bytes.data());

            if (FAILED(m_InfoQueue->GetMessage(Index, Message, &Size)) || strstr(Message->pDescription, "ID3D11Device ") != nullptr ||
                strstr(Message->pDescription, "Refcount: 0") != nullptr)
            {
                continue;
            }

            ++Leaks;
            capgras::Log("still alive: %s", Message->pDescription);
        }

        capgras::Log("Direct3D debug layer: %u messages, %llu objects still alive", m_DebugMessageCount, Leaks);
    }
}

std::wstring Device::GetAdapterName(void) const
{
    DXGI_ADAPTER_DESC Desc = {};

    return m_Adapter && SUCCEEDED(m_Adapter->GetDesc(&Desc)) ? Desc.Description : L"an unknown GPU";
}

void Device::SetDebugName(ID3D11DeviceChild& Object, const ObjectName& Name) const
{
    Object.SetPrivateData(WKPDID_D3DDebugObjectName, static_cast<UINT>(strlen(Name.Get())), Name.Get());
}

uint32_t Device::ReportDebugMessages(void)
{
    if (m_InfoQueue == nullptr)
    {
        return 0;
    }

    const uint64_t Count = m_InfoQueue->GetNumStoredMessages();

    for (uint64_t Index = 0; Index < Count; ++Index)
    {
        SIZE_T Size = 0;
        m_InfoQueue->GetMessage(Index, nullptr, &Size);
        std::vector<uint8_t> Bytes(Size);
        D3D11_MESSAGE* Message = reinterpret_cast<D3D11_MESSAGE*>(Bytes.data());

        if (SUCCEEDED(m_InfoQueue->GetMessage(Index, Message, &Size)) && Message->Severity <= D3D11_MESSAGE_SEVERITY_WARNING)
        {
            ++m_DebugMessageCount;
            capgras::Log("Direct3D: %s", Message->pDescription);
        }
    }

    m_InfoQueue->ClearStoredMessages();

    return m_DebugMessageCount;
}

} // namespace tp::rhi
