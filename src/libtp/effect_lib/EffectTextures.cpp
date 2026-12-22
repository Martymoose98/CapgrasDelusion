#include "libtp/effect_lib/EffectTextures.h"

#include <string>

#include "capgras/Log.h"
#include "libtp/eft/ResEfd.h"
#include "libtp/gx/ResTexture.h"
#include "libtp/res/ResourcePack.h"

namespace tp::effect_lib
{

void EffectTextures::Add(const eft::ResEfd& File, const res::ResourcePack& Pack)
{
    std::vector<const gx::ResTexture*>& Textures = m_Files[&File];
    Textures.assign(File.GetTextureCount(), nullptr);

    for (uint32_t Index = 0; Index < Textures.size(); ++Index)
    {
        const char* const Name = File.GetTextureName(static_cast<int32_t>(Index));
        const std::string FileName = std::string(Name != nullptr ? Name : "") + ".rtex";
        Textures[Index] = dynamic_cast<const gx::ResTexture*>(Pack.Find(fnd::HashTextPtr(FileName.c_str())));

        if (Textures[Index] == nullptr)
        {
            capgras::Log("an effect file has no texture %s", FileName.c_str());
        }
    }
}

rhi::RefPtr<rhi::TextureView> EffectTextures::Find(const eft::ResEfd* pFile, int32_t Texture) const
{
    const auto Found = m_Files.find(pFile);

    if (Found == m_Files.end() || Texture < 0 || static_cast<size_t>(Texture) >= Found->second.size())
    {
        return {};
    }

    const gx::ResTexture* const pTexture = Found->second[static_cast<size_t>(Texture)];

    return pTexture != nullptr ? pTexture->GetTextureView() : rhi::RefPtr<rhi::TextureView>();
}

} // namespace tp::effect_lib
