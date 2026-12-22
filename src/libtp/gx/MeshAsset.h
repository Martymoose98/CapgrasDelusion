#pragma once

#include <cstdint>
#include <span>

#include "capgras/ByteRange.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/gx/Material.h"
#include "libtp/gx/ResMesh.h"
#include "libtp/res/Asset.h"
#include "libtp/xon/Bxon.h"

namespace tp::gx
{

/**
 * @brief The model that a mesh's PACK is for, as the object in its .xap: the levels of detail, and which material each slot of them has.
 * The type's name is retail's (0x140CEBE80), its id is measured, the fields are read in the methods of tp::gx::AssetMeshV2.
 */
struct tpGxMeshAssetV2
{
    static constexpr uint32_t kTypeId = 0x8DDAB24E;

    /** @brief A material slot of a level's mesh, and the name of its material in m_Materials. */
    struct Slot
    {
        xon::hash_utf8_ptr m_Name;
        xon::hash_utf8_ptr m_MaterialName;
    };

    struct Level
    {
        xon::hash_utf8_ptr m_MeshName; // *.rmesh in the same PACK
        float m_Distance;              // 0 everywhere, and only used in a mode that is never set (0x1407D76D0)
        float m_ScreenSize;            // it is drawn while the mesh is smaller than this on the screen; 0 for the first
        uint32_t m_SlotCount;
        fnd::RelPtr<Slot> m_Slots;
    };

    /** @brief A material of the model. Its PACK mostly has the material's name, but not always. */
    struct Material
    {
        xon::hash_utf8_ptr m_Name;
        xon::hash_utf8_ptr m_PackName;
    };

    uint32_t m_TypeId;
    float m_ScreenSize; // nothing is drawn while the mesh is smaller than this; 0: always drawn
    uint32_t m_LevelCount;
    fnd::RelPtr<Level> m_Levels;
    uint32_t m_MaterialCount;
    fnd::RelPtr<Material> m_Materials;

    std::span<const Level> GetLevels(void) const noexcept { return { m_Levels.Get(), m_LevelCount }; }
    std::span<const Material> GetMaterials(void) const noexcept { return { m_Materials.Get(), m_MaterialCount }; }

    /**
     * @brief What a slot of a level's mesh is drawn with; the first of the model for a slot that the level does not know, and null only
     * for a model without any. In 0x1407D7250, with 0x1408533B0 (read).
     */
    const Material* FindMaterial(uint32_t LevelIndex, const char* SlotName) const noexcept;

    /** @brief Whether every table and name lies inside Bytes. Ours. */
    bool IsIntact(const capgras::ByteRange& Bytes) const noexcept;
};

static_assert(sizeof(tpGxMeshAssetV2::Slot) == 16);
static_assert(sizeof(tpGxMeshAssetV2::Level) == 24);
static_assert(sizeof(tpGxMeshAssetV2::Material) == 16);
static_assert(sizeof(tpGxMeshAssetV2) == 24);

/** @brief A model: meshes for its levels of detail, and their materials. Class name from RTTI. */
class AssetMeshV2 final : public res::Asset
{
public:
    bool Init(const res::ResourcePack& Pack) override;

    uint32_t GetLevelCount(void) const noexcept { return m_pObject->m_LevelCount; }

    /** @brief The size on the screen below which nothing is drawn. 0x140853260 (read). */
    float GetScreenSize(void) const noexcept { return m_pObject->m_ScreenSize; }

    /** @brief The size on the screen from which on a level is drawn. 0x1408532B0 (read). */
    float GetScreenSize(uint32_t Level) const noexcept { return m_pObject->GetLevels()[Level].m_ScreenSize; }

    /** @brief The mesh of a level, or null for one that is not in the PACK. 0x140853450 (read). */
    const ResMesh* GetMesh(uint32_t Level) const;

    /** @brief The material for a slot of a level's mesh; null when its PACK is not there. 0x1408532F0 (read). */
    const IAssetMaterialV2* FindMaterial(uint32_t Level, const char* SlotName) const;

private:
    const res::ResourcePack* m_pPack = nullptr;
    const tpGxMeshAssetV2* m_pObject = nullptr;
};

} // namespace tp::gx
