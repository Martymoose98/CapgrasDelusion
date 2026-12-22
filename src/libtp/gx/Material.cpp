#include "libtp/gx/Material.h"

#include <algorithm>
#include <cstring>

#include "libtp/gx/ResTexture.h"
#include "libtp/res/ResXonAssetParam.h"
#include "libtp/res/ResourcePack.h"

namespace tp::gx
{

// ---- The document --------------------------------------------------------------------------------------------------

const tpGxMaterialV2::Parameter* tpGxMaterialV2::ConstantBuffer::Find(uint32_t NameHash) const noexcept
{
    const std::span<const Parameter> Parameters = GetParameters();
    const auto IsIt = [NameHash](const Parameter& Known) { return Known.m_Name.m_Hash == NameHash; };
    const auto Found = std::find_if(Parameters.begin(), Parameters.end(), IsIt);

    return Found != Parameters.end() ? &*Found : nullptr;
}

bool tpGxMaterialV2::IsIntact(const capgras::ByteRange& Bytes) const noexcept
{
    if (!Bytes.ContainsText(m_Name.Get()) || !Bytes.ContainsArray(m_Programs.Get(), m_ProgramCount) ||
        !Bytes.ContainsArray(m_ConstantBuffers.Get(), m_ConstantBufferCount) ||
        !Bytes.ContainsArray(m_Textures.Get(), m_TextureCount) || !Bytes.ContainsArray(m_Variants.Get(), m_VariantCount))
    {
        return false;
    }

    const auto IsProgramInside = [&Bytes](const Program& Known)
    { return Bytes.ContainsText(Known.m_Pass.m_Text.Get()) && Bytes.ContainsText(Known.m_Pack.m_Text.Get()); };

    const auto IsBufferInside = [&Bytes](const ConstantBuffer& Buffer)
    {
        const auto Fits = [&Buffer](const Parameter& Known)
        {
            return Known.m_Count <= std::size(Known.m_Default) && Known.m_Offset <= Buffer.m_Size &&
                   Known.m_Count * sizeof(float) <= Buffer.m_Size - Known.m_Offset;
        };

        return Bytes.ContainsText(Buffer.m_Name.m_Text.Get()) && Bytes.ContainsArray(Buffer.m_Parameters.Get(), Buffer.m_ParameterCount) &&
               std::all_of(Buffer.GetParameters().begin(), Buffer.GetParameters().end(), Fits);
    };

    const auto IsTextureInside = [&Bytes](const tpGxMaterialInstanceV2::Texture& Known)
    { return Bytes.ContainsText(Known.m_Register.m_Text.Get()) && Bytes.ContainsText(Known.m_File.m_Text.Get()); };

    return std::all_of(GetPrograms().begin(), GetPrograms().end(), IsProgramInside) &&
           std::all_of(GetConstantBuffers().begin(), GetConstantBuffers().end(), IsBufferInside) &&
           std::all_of(GetTextures().begin(), GetTextures().end(), IsTextureInside);
}

// ---- What both have in common --------------------------------------------------------------------------------------

/** @brief The document of the PACK's asset, or null. */
template <typename T>
static const T* FindDocument(const res::ResourcePack& Pack)
{
    for (const auto& File : Pack.GetResources())
    {
        if (const auto* Asset = dynamic_cast<const res::ResXonAssetParam*>(File.get()))
        {
            return Asset->FindObject<T>();
        }
    }

    return nullptr;
}

/** @brief A PACK this one depends on, by the hash of its name. 0x1407B4200 (read at its callers). */
static const res::ResourcePack* FindDepend(const res::ResourcePack& Pack, uint32_t NameHash)
{
    for (const res::ResourcePack::Depend& Other : Pack.GetDepends())
    {
        if (Other.m_Name.GetHash() == NameHash)
        {
            return Other.m_Pack.Get();
        }
    }

    return nullptr;
}

static const ResTexture* FindTexture(const res::ResourcePack& Pack, const tpGxMaterialInstanceV2::Texture& Slot)
{
    return dynamic_cast<const ResTexture*>(Pack.Find(Slot.m_File.Get()));
}

static void WriteParameter(const tpGxMaterialV2::Parameter& Place, const float* Value, uint8_t* Target) noexcept
{
    if (Place.m_Kind == tpGxMaterialV2::ParameterKind::Float)
    {
        memcpy(Target + Place.m_Offset, Value, Place.m_Count * sizeof(float));
        return;
    }

    int32_t Integers[tpGxMaterialInstanceV2::kFloatsPerParameter] = {};
    std::transform(Value, Value + Place.m_Count, Integers, [](float Number) { return static_cast<int32_t>(Number); });
    memcpy(Target + Place.m_Offset, Integers, Place.m_Count * sizeof(int32_t));
}

static const tpGxMaterialInstanceV2::Variant* Find(std::span<const tpGxMaterialInstanceV2::Variant> Variants, uint32_t NameHash) noexcept
{
    const auto IsIt = [NameHash](const tpGxMaterialInstanceV2::Variant& Known) { return Known.m_Name.m_Hash == NameHash; };
    const auto Found = std::find_if(Variants.begin(), Variants.end(), IsIt);

    return Found != Variants.end() ? &*Found : nullptr;
}

// ---- A master ------------------------------------------------------------------------------------------------------

bool AssetMaterialV2::Init(const res::ResourcePack& Pack)
{
    m_pPack = &Pack;
    m_pMaterial = FindDocument<tpGxMaterialV2>(Pack);

    if (m_pMaterial == nullptr)
    {
        return false;
    }

    for (const tpGxMaterialInstanceV2::Texture& Slot : m_pMaterial->GetTextures())
    {
        m_Textures.push_back(FindTexture(Pack, Slot));
    }

    return true;
}

const AssetPassProgram* AssetMaterialV2::FindPassProgram(const char* Pass) const
{
    const uint32_t Hash = fnd::HashText(Pass);

    for (const tpGxMaterialV2::Program& Known : m_pMaterial->GetPrograms())
    {
        if (Known.m_Pass.m_Hash == Hash)
        {
            const res::ResourcePack* Program = FindDepend(*m_pPack, Known.m_Pack.m_Hash);

            return Program != nullptr ? Program->GetAsset<AssetPassProgram>() : nullptr;
        }
    }

    return nullptr;
}

bool AssetMaterialV2::FindVariant(uint32_t NameHash, int32_t& Value) const noexcept
{
    const tpGxMaterialInstanceV2::Variant* Found = Find(m_pMaterial->GetVariants(), NameHash);

    if (Found != nullptr)
    {
        Value = static_cast<int32_t>(Found->m_Value);
    }

    return Found != nullptr;
}

void AssetMaterialV2::FillConstants(size_t Index, uint8_t* Target) const noexcept
{
    for (const tpGxMaterialV2::Parameter& Known : GetConstantBuffers()[Index].GetParameters())
    {
        WriteParameter(Known, Known.m_Default, Target);
    }
}

// ---- A material ----------------------------------------------------------------------------------------------------

bool AssetMaterialInstanceV2::Init(const res::ResourcePack& Pack)
{
    m_pMaterial = FindDocument<tpGxMaterialInstanceV2>(Pack);
    const res::ResourcePack* Master = m_pMaterial != nullptr ? FindDepend(Pack, m_pMaterial->m_Master.m_Hash) : nullptr;
    m_pMaster = Master != nullptr ? Master->GetAsset<AssetMaterialV2>() : nullptr;

    if (m_pMaster == nullptr)
    {
        return false;
    }

    const std::span<const tpGxMaterialInstanceV2::Texture> Slots = m_pMaster->GetTextureSlots();

    for (size_t Index = 0; Index < Slots.size(); ++Index)
    {
        const tpGxMaterialInstanceV2::Texture* Own = m_pMaterial->FindTexture(Slots[Index].m_Register.m_Text.Get());
        const ResTexture* Texture = Own != nullptr ? FindTexture(Pack, *Own) : nullptr;
        m_Textures.push_back(Texture != nullptr ? Texture : m_pMaster->GetTexture(Index));
    }

    return true;
}

MaterialFlags AssetMaterialInstanceV2::GetFlags(void) const noexcept
{
    const auto Take = [](const auto& Own, auto& Target)
    {
        if (Own.m_bIsSet != 0)
        {
            Target = Own.m_Value;
        }
    };

    MaterialFlags Flags = m_pMaster->GetFlags();
    Take(m_pMaterial->m_CastsShadow, Flags.m_bCastsShadow);
    Take(m_pMaterial->m_Distortion, Flags.m_bDistortion);
    Take(m_pMaterial->m_TwoSided, Flags.m_bTwoSided);
    Take(m_pMaterial->m_WritesDepth, Flags.m_bWritesDepth);
    Take(m_pMaterial->m_BlendMode, Flags.m_Blend);

    return Flags;
}

bool AssetMaterialInstanceV2::FindVariant(uint32_t NameHash, int32_t& Value) const noexcept
{
    // A switch that the master does not know is not one.
    if (!m_pMaster->FindVariant(NameHash, Value))
    {
        return false;
    }

    const std::span<const tpGxMaterialInstanceV2::Variant> Variants(m_pMaterial->m_Variants.Get(), m_pMaterial->m_VariantCount);

    if (const tpGxMaterialInstanceV2::Variant* Own = Find(Variants, NameHash))
    {
        Value = static_cast<int32_t>(Own->m_Value);
    }

    return true;
}

void AssetMaterialInstanceV2::FillConstants(size_t Index, uint8_t* Target) const noexcept
{
    const tpGxMaterialV2::ConstantBuffer& Wanted = GetConstantBuffers()[Index];
    m_pMaster->FillConstants(Index, Target);

    for (const tpGxMaterialInstanceV2::ConstantBuffer& Own : m_pMaterial->GetConstantBuffers())
    {
        if (Own.m_Name.m_Hash != Wanted.m_Name.m_Hash)
        {
            continue;
        }

        for (const tpGxMaterialInstanceV2::Parameter& Set : Own.GetParameters())
        {
            if (const tpGxMaterialV2::Parameter* Place = Wanted.Find(Set.m_Name.m_Hash))
            {
                WriteParameter(*Place, Set.m_Value, Target);
            }
        }

        return;
    }
}

} // namespace tp::gx
