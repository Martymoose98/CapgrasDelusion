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

void GxCentral::Finalize(void)
{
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
