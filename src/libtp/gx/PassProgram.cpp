#include "libtp/gx/PassProgram.h"

#include <algorithm>
#include <cstdio>

#include "libtp/res/ResXonAssetParam.h"
#include "libtp/res/ResourcePack.h"

namespace tp::gx
{

bool tpGxPassProgram::IsIntact(const capgras::ByteRange& Bytes) const noexcept
{
    if (m_VariantCount < 0 || m_EntryCount < 0 || !Bytes.ContainsArray(m_Variants.Get(), m_VariantCount) ||
        !Bytes.ContainsArray(m_Entries.Get(), m_EntryCount))
    {
        return false;
    }

    const auto IsInside = [&Bytes](const Variant& Known)
    {
        return Bytes.ContainsText(Known.m_Name.m_Text.Get()) && Known.m_ValueCount >= 0 &&
               Bytes.ContainsArray(Known.m_Values.Get(), Known.m_ValueCount);
    };

    return std::all_of(GetVariants().begin(), GetVariants().end(), IsInside);
}

bool AssetPassProgram::Init(const res::ResourcePack& Pack)
{
    for (const auto& File : Pack.GetResources())
    {
        const auto* Asset = dynamic_cast<const res::ResXonAssetParam*>(File.get());
        const tpGxPassProgram* Program = Asset != nullptr ? Asset->FindObject<tpGxPassProgram>() : nullptr;

        if (Program == nullptr)
        {
            continue;
        }

        m_pPack = &Pack;
        m_pProgram = Program;
        m_FileName = Asset->GetName();
        m_FileName.erase(std::min(m_FileName.rfind('.'), m_FileName.size()));

        m_Sorted.clear();
        m_Sorted.reserve(Program->GetEntries().size());

        for (const tpGxPassProgram::Entry& Entry : Program->GetEntries())
        {
            m_Sorted.push_back(&Entry);
        }

        std::sort(m_Sorted.begin(), m_Sorted.end(), [](const auto* Left, const auto* Right) { return Left->m_Key < Right->m_Key; });

        return true;
    }

    return false;
}

VariantValues AssetPassProgram::GetDefaults(void) const
{
    VariantValues Values;

    for (const tpGxPassProgram::Variant& Known : GetVariants())
    {
        Values.push_back(Known.m_Default);
    }

    return Values;
}

bool AssetPassProgram::HasVariant(const char* Name) const noexcept
{
    const uint32_t Hash = fnd::HashText(Name);
    const auto IsIt = [Hash](const tpGxPassProgram::Variant& Known) { return Known.m_Name.m_Hash == Hash; };

    return std::any_of(GetVariants().begin(), GetVariants().end(), IsIt);
}

static int32_t CorrectValue(const tpGxPassProgram::Variant& Known, int32_t Value) noexcept
{
    const std::span<const int32_t> Values = Known.GetValues();

    return std::find(Values.begin(), Values.end(), Value) != Values.end() ? Value : Known.m_Default;
}

void AssetPassProgram::SetVariant(VariantValues& Values, const char* Name, int32_t Value) const noexcept
{
    const std::span<const tpGxPassProgram::Variant> Variants = GetVariants();
    const uint32_t Hash = fnd::HashText(Name);

    for (size_t Index = 0; Index < Variants.size(); ++Index)
    {
        if (Variants[Index].m_Name.m_Hash == Hash)
        {
            Values[Index] = CorrectValue(Variants[Index], Value);
            return;
        }
    }
}

void AssetPassProgram::Correct(VariantValues& Values) const noexcept
{
    const std::span<const tpGxPassProgram::Variant> Variants = GetVariants();

    for (size_t Index = 0; Index < Variants.size(); ++Index)
    {
        Values[Index] = CorrectValue(Variants[Index], Values[Index]);
    }
}

uint32_t AssetPassProgram::MakeKey(const VariantValues& Values) noexcept
{
    static constexpr uint32_t kOffsetBasis = 0x811C9DC5;
    static constexpr uint32_t kPrime = 0x1000193;

    const uint8_t* const Bytes = reinterpret_cast<const uint8_t*>(Values.data());
    uint32_t Key = kOffsetBasis;

    for (size_t Index = 0; Index < Values.size() * sizeof(int32_t); ++Index)
    {
        Key = (Key ^ Bytes[Index]) * kPrime;
    }

    return Key;
}

const tpGxPassProgram::Entry* AssetPassProgram::FindEntry(const VariantValues& Values) const noexcept
{
    const uint32_t Key = MakeKey(Values);
    const auto Found =
        std::lower_bound(m_Sorted.begin(), m_Sorted.end(), Key, [](const auto* Entry, uint32_t Wanted) { return Entry->m_Key < Wanted; });

    return Found != m_Sorted.end() && (*Found)->m_Key == Key ? *Found : nullptr;
}

AssetPassProgram::Shaders AssetPassProgram::GetShaders(const tpGxPassProgram::Entry& Entry) const
{
    const auto Make = [](ResShader* File) { return File != nullptr ? File->GetShader() : rhi::RefPtr<rhi::Shader>(); };
    const std::array<ResShader*, 2> Files = FindFiles(Entry);

    return { Make(Files[0]), Make(Files[1]) };
}

std::array<ResShader*, 2> AssetPassProgram::FindFiles(const tpGxPassProgram::Entry& Entry) const
{
    return { FindFile("%s_vv.%u.shbin", Entry.m_VertexShader), FindFile("%s_p.%u.shbin", Entry.m_PixelShader) };
}

ResShader* AssetPassProgram::FindFile(const char* Format, uint32_t Number) const
{
    char Name[128];
    snprintf(Name, sizeof(Name), Format, m_FileName.c_str(), Number);

    return dynamic_cast<ResShader*>(m_pPack->Find(fnd::HashTextPtr(Name)));
}

} // namespace tp::gx
