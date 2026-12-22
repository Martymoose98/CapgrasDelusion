#include "libtp/mot/MotionPackages.h"

#include <cstring>

namespace tp::mot
{

bool MotionPackages::Add(const res::Kpk& Package)
{
    if (!Package.IsValid() || m_Packages.size() >= static_cast<size_t>(kMaxPackages))
    {
        return false;
    }

    m_Packages.push_back(Package);

    return true;
}

void MotionPackages::KeepFirst(int32_t Packages) noexcept
{
    if (Packages >= 0 && Packages < GetPackageCount())
    {
        m_Packages.erase(m_Packages.begin() + Packages, m_Packages.end());
    }
}

int32_t MotionPackages::GetCount(void) const noexcept
{
    int32_t Count = 0;

    for (const res::Kpk& Package : m_Packages)
    {
        Count += Package.GetCount();
    }

    return Count;
}

std::span<const uint8_t> MotionPackages::GetBytes(int32_t Index) const noexcept
{
    for (const res::Kpk& Package : m_Packages)
    {
        if (Index < Package.GetCount())
        {
            return Package.GetBytes(Index);
        }

        Index -= Package.GetCount();
    }

    return {};
}

std::string MotionPackages::GetName(int32_t Index) const
{
    const std::span<const uint8_t> Bytes = GetBytes(Index);

    if (Bytes.size() < sizeof(CmfHeader))
    {
        return {};
    }

    const char* const pName = reinterpret_cast<const CmfHeader*>(Bytes.data())->m_Name;

    return std::string(pName, strnlen(pName, CmfHeader::kNameSize));
}

int32_t MotionPackages::Find(const char* Name) const noexcept
{
    for (int32_t Index = 0; Name != nullptr && Index < GetCount(); ++Index)
    {
        const std::span<const uint8_t> Bytes = GetBytes(Index);

        // Only the header is looked at: to check every track of every motion would take long.
        if (Bytes.size() >= sizeof(CmfHeader) &&
            _strnicmp(Name, reinterpret_cast<const CmfHeader*>(Bytes.data())->m_Name, CmfHeader::kNameSize) == 0)
        {
            return Index;
        }
    }

    return kNoMotion;
}

} // namespace tp::mot
