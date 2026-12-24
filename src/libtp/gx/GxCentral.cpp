#include "libtp/gx/GxCentral.h"

#include <utility>

#include "libtp/gx/ResMesh.h"
#include "libtp/gx/ResTexture.h"

namespace tp::gx
{

static constexpr uint32_t kWrap = 0;

GxCentral& GxCentral::GetInstance(void)
{
    static GxCentral s_Instance;

    return s_Instance;
}

/** @brief A sampler that repeats the texture or ends with it. @param Anisotropy 0 for none */
static rhi::SamplerDesc MakeSamplerDesc(bool IsLinear, uint32_t Address, uint32_t Anisotropy) noexcept
{
    rhi::SamplerDesc Desc;
    Desc.m_bMinLinear = Desc.m_bMagLinear = Desc.m_bMipLinear = IsLinear ? 1u : 0u;
    Desc.m_AddressU = Desc.m_AddressV = Desc.m_AddressW = Address;
    Desc.m_MaxAnisotropy = Anisotropy;

    return Desc;
}

void GxCentral::Initialize(rhi::Device& Device)
{
    static constexpr uint32_t kFixedAnisotropy = 2;
    static constexpr uint32_t kClamp = 2;
    static constexpr uint32_t kBorder = 3;
    static constexpr uint32_t kLessEqual = 4;
    static constexpr uint32_t kGreaterEqual = 6;
    static constexpr uint32_t kBlack = 1;
    static constexpr uint32_t kWhite = 2;

    m_pDevice = &Device;

    const auto Make = [&Device](bool IsLinear, uint32_t Address, uint32_t Anisotropy)
    { return Device.CreateSampler(MakeSamplerDesc(IsLinear, Address, Anisotropy)); };

    const auto MakeShadow = [&Device](uint32_t CompareFunction, uint32_t BorderColor)
    {
        rhi::SamplerDesc Desc;
        Desc.m_AddressU = Desc.m_AddressV = Desc.m_AddressW = kBorder;
        Desc.m_bCompare = true;
        Desc.m_CompareFunction = CompareFunction;
        Desc.m_BorderColor = BorderColor;

        return Device.CreateSampler(Desc);
    };

    m_Samplers = { Make(false, kWrap, 0),
                   Make(true, kWrap, 0),
                   Make(true, kWrap, kFixedAnisotropy),
                   Make(false, kClamp, 0),
                   Make(true, kClamp, 0),
                   Make(true, kClamp, kFixedAnisotropy),
                   MakeShadow(kLessEqual, kWhite),
                   MakeShadow(kGreaterEqual, kBlack) };
    m_TextureSampler = Make(true, kWrap, m_Anisotropy);
}

void GxCentral::SetAnisotropy(uint32_t Value)
{
    if (std::exchange(m_Anisotropy, Value) == Value || m_pDevice == nullptr || !m_TextureSampler)
    {
        return;
    }

    m_pDevice->WaitIdle(); // the last frame is replayed with the old one
    m_TextureSampler->Initialize(*m_pDevice, MakeSamplerDesc(true, kWrap, Value));
}

const rhi::RefPtr<rhi::Sampler>& GxCentral::GetSampler(PassSampler Wanted) const noexcept
{
    return Wanted == PassSampler::Default ? m_TextureSampler : m_Samplers[static_cast<size_t>(Wanted)];
}

void GxCentral::Finalize(void)
{
    m_Samplers = {};
    m_TextureSampler.Reset();
    m_Pending.clear();
    m_Uploads = {};
    m_pDevice = nullptr;
}

bool GxCentral::CreateResTexture(ResTexture& Texture)
{
    if (m_pDevice == nullptr || !Texture.CreateTexture(*m_pDevice))
    {
        return false;
    }

    const std::lock_guard<std::mutex> Guard(m_Lock);
    m_Pending.push_back(&Texture);

    return true;
}

bool GxCentral::CreateResMesh(ResMesh& Mesh)
{
    return m_pDevice != nullptr && Mesh.CreateBuffers(*m_pDevice);
}

void GxCentral::Forget(ResTexture& Texture)
{
    const std::lock_guard<std::mutex> Guard(m_Lock);
    std::erase(m_Pending, &Texture);
}

void GxCentral::RecordInitCommands(rhi::CommandList& Commands)
{
    const std::lock_guard<std::mutex> Guard(m_Lock);

    for (ResTexture* Texture : m_Pending)
    {
        rhi::RefPtr<rhi::Texture> Upload = Texture->CopyToGpu(*m_pDevice, Commands);

        if (Upload)
        {
            m_Uploads[m_Frame].push_back(std::move(Upload));
        }
    }

    m_Pending.clear();
}

void GxCentral::ReadyToNextFrame(void)
{
    const std::lock_guard<std::mutex> Guard(m_Lock);
    m_Frame = (m_Frame + 1) % kFramesInFlight;
    m_Uploads[m_Frame].clear();
}

size_t GxCentral::GetUploadCount(void) const noexcept
{
    size_t Count = 0;

    for (const std::vector<rhi::RefPtr<rhi::Texture>>& Uploads : m_Uploads)
    {
        Count += Uploads.size();
    }

    return Count;
}

} // namespace tp::gx
