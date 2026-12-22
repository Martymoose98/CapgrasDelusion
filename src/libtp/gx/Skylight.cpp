#include "libtp/gx/Skylight.h"

#include <algorithm>
#include <iterator>

#include "libtp/res/ResXonAssetParam.h"
#include "libtp/res/ResourcePack.h"

namespace tp::gx
{

bool tpGxSkyLight::IsIntact(const capgras::ByteRange& Bytes) const noexcept
{
    const auto IsName = [&Bytes](const xon::hash_utf8_ptr& Name)
    { return Name.m_Text.Get() == nullptr || Bytes.ContainsText(Name.m_Text.Get()); };

    return IsName(m_Diffuse) && IsName(m_Specular);
}

static const ResTexture* FindTexture(const res::ResourcePack& Pack, const xon::hash_utf8_ptr& Name)
{
    return Name.m_Text.Get() != nullptr ? dynamic_cast<const ResTexture*>(Pack.Find(Name.Get())) : nullptr;
}

static rhi::RefPtr<rhi::TextureView> GetView(const ResTexture* Texture)
{
    return Texture != nullptr ? Texture->GetTextureView() : rhi::RefPtr<rhi::TextureView>();
}

bool AssetSkylight::Init(const res::ResourcePack& Pack)
{
    for (const auto& File : Pack.GetResources())
    {
        const auto* Asset = dynamic_cast<const res::ResXonAssetParam*>(File.get());
        const tpGxSkyLight* Object = Asset != nullptr ? Asset->FindObject<tpGxSkyLight>() : nullptr;

        if (Object != nullptr)
        {
            m_pObject = Object;
            m_pDiffuse = FindTexture(Pack, Object->m_Diffuse);
            m_pSpecular = FindTexture(Pack, Object->m_Specular);

            return true;
        }
    }

    return false;
}

void AssetSkylight::SetTo(SceneSkyLight& Light) const
{
    Light.m_Diffuse = GetView(m_pDiffuse);
    Light.m_Specular = GetView(m_pSpecular);
    std::copy(std::begin(m_pObject->m_Harmonics), std::end(m_pObject->m_Harmonics), Light.m_Harmonics);
}

void AssetSkylight::SetTo(SceneLocalSkyLight& Light) const
{
    Light.m_Specular = GetView(m_pSpecular);
}

} // namespace tp::gx
