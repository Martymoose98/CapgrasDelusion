#include "libtp/res/Resource.h"

#include <cstring>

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

    if (Dot == nullptr)
    {
        return nullptr;
    }

    const auto Found = m_Creators.find(fnd::HashText(Dot + 1));

    return Found != m_Creators.end() ? Found->second() : nullptr;
}

std::unique_ptr<Asset> ResourceFactory::CreateAsset(uint32_t TypeId) const
{
    const auto Found = m_AssetCreators.find(TypeId);

    return Found != m_AssetCreators.end() ? Found->second() : nullptr;
}

} // namespace tp::res
