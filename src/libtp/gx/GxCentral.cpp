#include "libtp/gx/GxCentral.h"

#include "libtp/gx/ResMesh.h"
#include "libtp/gx/ResTexture.h"

namespace tp::gx
{

GxCentral& GxCentral::GetInstance(void)
{
    static GxCentral s_Instance;

    return s_Instance;
}

void GxCentral::Initialize(rhi::Device& Device)
{
    static constexpr uint32_t kBestAnisotropy = 16; // the first of the five settings; the others are 8, 4, 2 and 2 (0x1403B3E30, read)

    m_pDevice = &Device;

    rhi::SamplerDesc Desc;
    Desc.m_AddressU = 0;
    Desc.m_AddressV = 0;
    Desc.m_AddressW = 0;
    m_LinearWrap = Device.CreateSampler(Desc);

    Desc.m_MaxAnisotropy = kBestAnisotropy;
    m_AnisotropicWrap = Device.CreateSampler(Desc);

    Desc.m_MaxAnisotropy = 0;
    Desc.m_bMinLinear = 0;
    Desc.m_bMagLinear = 0;
    Desc.m_bMipLinear = 0;
    m_PointWrap = Device.CreateSampler(Desc);
}

const rhi::RefPtr<rhi::Sampler>& GxCentral::GetSampler(MaterialPipelineInitializerBase::PassSampler Wanted) const noexcept
{
    using PassSampler = MaterialPipelineInitializerBase::PassSampler;

    return Wanted == PassSampler::Default ? m_AnisotropicWrap : Wanted == PassSampler::PointWrap ? m_PointWrap : m_LinearWrap;
}

void GxCentral::Finalize(void)
{
    m_PointWrap.Reset();
    m_LinearWrap.Reset();
    m_AnisotropicWrap.Reset();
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
    m_Frame = (m_Frame + 1) % kFramesInFlight;
    m_Uploads[m_Frame].clear();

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

} // namespace tp::gx
