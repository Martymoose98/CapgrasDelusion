#include "libtp/res/Resource.h"

#include <cstring>

#include "libtp/res/ResFile.h"

namespace tp::res
{

void Resource::SetHeader(const fnd::HashTextPtr& Name, std::span<const uint8_t> Header) noexcept
{
    m_Hash = Name.GetHash();
    m_Name.Set(Name.GetText());
    m_Header = Header;
}

void ResourceFactory::Register(const char* Extension, Creator Function)
{
    m_Creators[fnd::HashText(Extension)] = std::move(Function);
}

std::unique_ptr<Resource> ResourceFactory::Create(const char* FileName) const
{
    const char* Slash = strrchr(FileName, '/');
    const char* Dot = strrchr(Slash != nullptr ? Slash : FileName, '.');
    const auto Found = Dot != nullptr ? m_Creators.find(fnd::HashText(Dot + 1)) : m_Creators.end();

    return Found != m_Creators.end() ? Found->second() : std::make_unique<ResFile>();
}

std::unique_ptr<Asset> ResourceFactory::CreateAsset(uint32_t TypeId) const
{
    const auto Found = m_AssetCreators.find(TypeId);

    return Found != m_AssetCreators.end() ? Found->second() : nullptr;
}

} // namespace tp::res
