#include "libtp/res/ResourcePack.h"

#include <algorithm>
#include <cstring>

#include "capgras/ByteRange.h"

namespace tp::res
{

ResourcePack::ResourcePack(const fnd::HashTextPtr& Name) noexcept : m_Name(Name.GetText()), m_Key(Name.GetHash(), m_Name.Get())
{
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

    const capgras::ByteRange Bytes(m_Bytes.data(), Header.m_HeaderPartSize);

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
