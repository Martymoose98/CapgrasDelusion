#include "libtp/res/ResourcePack.h"

#include <algorithm>
#include <cstring>

#include "capgras/Log.h"
#include "libtp/res/ResXonAssetParam.h"

namespace tp::res
{

ResourcePack::ResourcePack(const fnd::HashTextPtr& Name, IResourceLoader* Loader) noexcept
    : m_Name(Name.GetText()), m_Key(Name.GetHash(), m_Name.Get()), m_pLoader(Loader)
{
}

void ResourcePack::ReleaseHandle(void) noexcept
{
    if (--m_HandleCount > 0)
    {
        return;
    }

    if (m_bIsAbandoned)
    {
        delete this;
    }
    else if (m_pLoader != nullptr)
    {
        m_pLoader->RequestRelease(*this);
    }
}

void ResourcePack::Abandon(std::unique_ptr<ResourcePack> Pack) noexcept
{
    if (Pack->GetHandleCount() > 0)
    {
        Pack->m_pLoader = nullptr;
        Pack.release()->m_bIsAbandoned = true;
    }
}

void ResourcePack::CreateResources(const ResourceFactory& Factory)
{
    const auto Add = [this, &Factory](const xon::hash_utf8_ptr& Name, const uint8_t* Document, uint32_t Size) -> Resource*
    {
        std::unique_ptr<Resource> Made = Factory.Create(Name.m_Text.Get());

        if (Made == nullptr)
        {
            return nullptr;
        }

        Made->SetHeader(Name.Get(), { Document, Size });
        m_Resources.push_back(std::move(Made));

        return m_Resources.back().get();
    };

    // Retail looks at the first asset only; no pack has two.
    if (!GetAssets().empty())
    {
        const PackHeader::Asset& Asset = GetAssets().front();
        const auto* Document = dynamic_cast<ResXonAssetParam*>(Add(Asset.m_Name, Asset.m_Document.Get(), Asset.m_DocumentSize));
        m_Asset = Document != nullptr ? Factory.CreateAsset(Document->GetFirstTypeId()) : nullptr;
    }

    for (const PackHeader::File& File : GetFiles())
    {
        Resource* Made = Add(File.m_Name, File.m_Document.Get(), File.m_DocumentSize);

        if (Made != nullptr)
        {
            Made->SetData(GetData(File));
        }
    }

    for (const PackHeader::Import& Import : GetImports())
    {
        if (Import.IsWanted())
        {
            m_Depends.push_back({ Import.m_Name.Get(), {} });
        }
    }
}

void ResourcePack::InitResources(void)
{
    for (const std::unique_ptr<Resource>& Part : m_Resources)
    {
        Part->Init();
    }

    if (m_Asset != nullptr && !m_Asset->Init(*this))
    {
        capgras::Log("%s: damaged, or something it needs is missing", m_Key.GetText());
        m_Asset.reset();
    }
}

void ResourcePack::ReleaseResources(void)
{
    for (const std::unique_ptr<Resource>& Part : m_Resources)
    {
        Part->Release();
    }

    m_Asset.reset();
    m_Resources.clear();
    m_Depends.clear();
}

Resource* ResourcePack::FindOwnResource(uint32_t Hash) const noexcept
{
    for (const std::unique_ptr<Resource>& Part : m_Resources)
    {
        if (Part->GetHash() == Hash)
        {
            return Part.get();
        }
    }

    return nullptr;
}

Resource* ResourcePack::Find(const fnd::HashTextPtr& Name) const
{
    Resource* Found = FindOwnResource(Name.GetHash());

    for (const Depend& Needed : m_Depends)
    {
        Found = Found == nullptr && Needed.m_Pack ? Needed.m_Pack->FindOwnResource(Name.GetHash()) : Found;
    }

    // Retail collects the packs behind the packs once (0x1407B8DC0) and looks through them last.
    for (const Depend& Needed : m_Depends)
    {
        Found = Found == nullptr && Needed.m_Pack ? Needed.m_Pack->Find(Name) : Found;
    }

    return Found;
}

const char* GetStateName(ResourcePack::State State) noexcept
{
    static constexpr const char* kNames[] = {
        "Newborn",     "Req_Load", "LoadFile", "CreateAsset", "Loaded", "LoadFailed",  "Wait_Depend",
        "Req_Init",    "Init",     "Complete", "Ready",       "Req_Release", "Release", "Destory", // the typing error is retail's
        "Error_not_found", "Error_not_found_DependResource",
    };

    return kNames[static_cast<int32_t>(State)];
}

bool ResourcePack::Load(std::vector<uint8_t> Unpacked, std::string& Error)
{
    m_Bytes = std::move(Unpacked);

    if (!IsIntact(Error))
    {
        m_Bytes.clear();
        return false;
    }

    return true;
}

std::span<const PackHeader::Import> ResourcePack::GetImports(void) const noexcept
{
    return { GetHeader().m_Imports.Get(), GetHeader().m_ImportCount };
}

std::span<const PackHeader::Asset> ResourcePack::GetAssets(void) const noexcept
{
    return { GetHeader().m_Assets.Get(), GetHeader().m_AssetCount };
}

std::span<const PackHeader::File> ResourcePack::GetFiles(void) const noexcept
{
    return { GetHeader().m_Files.Get(), GetHeader().m_FileCount };
}

const xon::BxonHeader* ResourcePack::GetBxon(const uint8_t* Document, uint32_t Size) noexcept
{
    if (Size < sizeof(xon::BxonHeader) || memcmp(Document, xon::kBxonMagic, sizeof(xon::kBxonMagic)) != 0)
    {
        return nullptr;
    }

    return reinterpret_cast<const xon::BxonHeader*>(Document);
}

std::span<const uint8_t> ResourcePack::GetData(const PackHeader::File& File) const noexcept
{
    const PackHeader& Header = GetHeader();

    if (!File.HasData() || m_Bytes.size() != Header.m_TotalSize)
    {
        return {};
    }

    const uint32_t Start = File.GetDataOffset();
    uint32_t End = Header.m_DataPartSize;

    for (const PackHeader::File& Other : GetFiles())
    {
        if (Other.HasData() && Other.GetDataOffset() > Start)
        {
            End = std::min(End, Other.GetDataOffset());
        }
    }

    return { m_Bytes.data() + Header.m_HeaderPartSize + Start, End - Start };
}

bool ResourcePack::IsIntact(std::string& Error) const
{
    if (m_Bytes.size() < sizeof(PackHeader))
    {
        Error = "too short for a PACK";
        return false;
    }

    const PackHeader& Header = GetHeader();

    if (memcmp(Header.m_Magic, PackHeader::kMagic, sizeof(PackHeader::kMagic)) != 0 || Header.m_Version != PackHeader::kVersion)
    {
        Error = "not a PACK of version 4";
        return false;
    }

    if (uint64_t{ Header.m_HeaderPartSize } + Header.m_DataPartSize != Header.m_TotalSize ||
        (m_Bytes.size() != Header.m_TotalSize && m_Bytes.size() != Header.m_HeaderPartSize))
    {
        Error = "the PACK's sizes do not fit its bytes";
        return false;
    }

    const capgras::ByteRange Bytes = GetHeaderPart();

    if (!Bytes.ContainsArray(Header.m_Imports.Get(), Header.m_ImportCount) ||
        !Bytes.ContainsArray(Header.m_Assets.Get(), Header.m_AssetCount) || !Bytes.ContainsArray(Header.m_Files.Get(), Header.m_FileCount))
    {
        Error = "a table lies outside the header part";
        return false;
    }

    const auto IsEntryInside = [&Bytes](const xon::hash_utf8_ptr& Name, const uint8_t* Document, uint32_t Size)
    {
        return Bytes.ContainsText(Name.m_Text.Get()) && Bytes.Contains(Document, Size) &&
               (GetBxon(Document, Size) == nullptr || xon::IsBxon(Bytes, Document, 0));
    };

    bool Inside = true;

    for (const PackHeader::Import& Import : GetImports())
    {
        Inside = Inside && Bytes.ContainsText(Import.m_Name.m_Text.Get());
    }

    for (const PackHeader::Asset& Asset : GetAssets())
    {
        Inside = Inside && IsEntryInside(Asset.m_Name, Asset.m_Document.Get(), Asset.m_DocumentSize);
    }

    for (const PackHeader::File& File : GetFiles())
    {
        Inside = Inside && IsEntryInside(File.m_Name, File.m_Document.Get(), File.m_DocumentSize) &&
                  (!File.HasData() || File.GetDataOffset() <= Header.m_DataPartSize);
    }

    if (!Inside)
    {
        Error = "an entry lies outside its part";
        return false;
    }

    return true;
}

} // namespace tp::res
