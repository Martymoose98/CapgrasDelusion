#include "libtp/gx/MeshAsset.h"

#include <algorithm>

#include "libtp/fnd/Hash.h"
#include "libtp/res/ResXonAssetParam.h"
#include "libtp/res/ResourcePack.h"

namespace tp::gx
{

const tpGxMeshAssetV2::Material* tpGxMeshAssetV2::FindMaterial(uint32_t LevelIndex, const char* SlotName) const noexcept
{
    const std::span<const Material> Materials = GetMaterials();

    if (LevelIndex >= m_LevelCount || Materials.empty())
    {
        return nullptr;
    }

    const Level& Owner = GetLevels()[LevelIndex];
    const std::span<const Slot> Slots(Owner.m_Slots.Get(), Owner.m_SlotCount);
    const uint32_t SlotHash = fnd::HashText(SlotName);
    const auto Wanted = std::find_if(Slots.begin(), Slots.end(), [SlotHash](const Slot& One) { return One.m_Name.m_Hash == SlotHash; });

    if (Wanted == Slots.end())
    {
        return &Materials.front();
    }

    const uint32_t MaterialHash = Wanted->m_MaterialName.m_Hash;
    const auto Found =
        std::find_if(Materials.begin(), Materials.end(), [MaterialHash](const Material& One) { return One.m_Name.m_Hash == MaterialHash; });

    return Found != Materials.end() ? &*Found : &Materials.front();
}

bool tpGxMeshAssetV2::IsIntact(const capgras::ByteRange& Bytes) const noexcept
{
    const auto IsName = [&Bytes](const xon::hash_utf8_ptr& Name) { return Bytes.ContainsText(Name.m_Text.Get()); };

    if (!Bytes.ContainsArray(m_Levels.Get(), m_LevelCount) || !Bytes.ContainsArray(m_Materials.Get(), m_MaterialCount))
    {
        return false;
    }

    const auto IsSlotIntact = [&IsName](const Slot& One) { return IsName(One.m_Name) && IsName(One.m_MaterialName); };
    const auto IsMaterialIntact = [&IsName](const Material& One) { return IsName(One.m_Name) && IsName(One.m_PackName); };
    const auto IsLevelIntact = [&](const Level& One)
    {
        return IsName(One.m_MeshName) && Bytes.ContainsArray(One.m_Slots.Get(), One.m_SlotCount) &&
               std::all_of(One.m_Slots.Get(), One.m_Slots.Get() + One.m_SlotCount, IsSlotIntact);
    };

    return std::all_of(GetLevels().begin(), GetLevels().end(), IsLevelIntact) &&
           std::all_of(GetMaterials().begin(), GetMaterials().end(), IsMaterialIntact);
}

bool AssetMeshV2::Init(const res::ResourcePack& Pack)
{
    for (const auto& File : Pack.GetResources())
    {
        const auto* Asset = dynamic_cast<const res::ResXonAssetParam*>(File.get());
        const tpGxMeshAssetV2* Object = Asset != nullptr ? Asset->FindObject<tpGxMeshAssetV2>() : nullptr;

        if (Object != nullptr)
        {
            m_pPack = &Pack;
            m_pObject = Object;

            return true;
        }
    }

    return false;
}

const ResMesh* AssetMeshV2::GetMesh(uint32_t Level) const
{
    return Level < GetLevelCount() ? dynamic_cast<const ResMesh*>(m_pPack->Find(m_pObject->GetLevels()[Level].m_MeshName.Get())) : nullptr;
}

const IAssetMaterialV2* AssetMeshV2::FindMaterial(uint32_t Level, const char* SlotName) const
{
    const tpGxMeshAssetV2::Material* Material = m_pObject->FindMaterial(Level, SlotName);

    if (Material == nullptr)
    {
        return nullptr;
    }

    for (const res::ResourcePack::Depend& Needed : m_pPack->GetDepends())
    {
        if (Needed.m_Name.GetHash() == Material->m_PackName.m_Hash && Needed.m_Pack)
        {
            return Needed.m_Pack->GetAsset<IAssetMaterialV2>();
        }
    }

    return nullptr;
}

} // namespace tp::gx
