#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "libtp/gx/MaterialPipeline.h"
#include "libtp/gx/ResMesh.h"
#include "libtp/math/BoundingBox.h"
#include "libtp/math/KMath.h"

namespace tp::gx
{

/** @brief What a pass gives every mesh it draws. Retail's scene pass pipeline (0x140906E20) carries the same. */
struct MeshPassContext
{
    uint32_t m_Pass = 0; // its number in GetMaterialPasses
    uint32_t m_FrameSlot = 0;
    const rhi::ConstantBufferView* m_pScene = nullptr;      // SystemCbScene
    const rhi::ConstantBufferView* m_pLightProbe = nullptr; // SystemCbLightProbe
    const rhi::ConstantBufferView* m_pShadow = nullptr;     // SystemCbShadowGenerate, for the shadow passes
    const rhi::ConstantBufferView* m_pRimLight = nullptr;   // SystemCbRimLight
};

/**
 * @brief A mesh in the scene with its materials, at one place or at many. Class names from RTTI: tp::gx::SceneMeshV2 for one place, a node of
 * the scene, and SceneInstancedMeshV2 for many; what they share is read in 0x1407D76D0 and 0x1407D7250. Ours is one class, and draws the
 * most detailed level of a mesh only: retail chooses by its size on the screen (0x1407D5200, read), which is not built yet.
 */
class SceneMesh
{
public:
    static constexpr uint32_t kFramesInFlight = 2;

    /** @brief At Worlds.size() places; more than one, or bIsInstanced, uses the shaders for instances. False when nothing can be drawn. */
    bool Initialize(rhi::Device& Device, const res::ResourcePack& MeshPack, std::span<const K_MATH::CMatrix> Worlds, bool bIsInstanced);

    /** @brief The parts that take part in the pass. 0x140907690 for one place, 0x140906EA0 for many (read). */
    void Draw(rhi::CommandList& Commands, const MeshPassContext& Context) const;

    /** @brief How many draws the last Initialize has prepared for a pass. Ours. */
    size_t GetPartCount(uint32_t Pass) const noexcept;

    const tpGxMeshHead& GetHead(void) const noexcept { return *m_pMesh->GetMeshHead(); }

    /** @brief The box round it at all its places. */
    const K_MATH::BoundingBox& GetWorldBox(void) const noexcept { return m_WorldBox; }

private:
    /** @brief A material with its numbers on the GPU. tp::gx::SceneMaterialParameterV2 (RTTI), 0x14084CE90 (read). */
    struct MaterialParameters
    {
        const IAssetMaterialV2* m_pMaterial = nullptr;
        std::vector<rhi::RefPtr<rhi::ConstantBufferView>> m_Constants; // in the order of the master's
    };

    /** @brief A material in one pass, for the vertices of some of the shapes. */
    struct PassMaterial
    {
        std::unique_ptr<ScenePassPipeline> m_Pipeline;
        std::array<rhi::RefPtr<rhi::DescriptorSet>, kFramesInFlight> m_Descriptors;
    };

    struct Part
    {
        const ResMesh::ShapeBuffers* m_pShape = nullptr;
        uint32_t m_FirstIndex = 0;
        uint32_t m_IndexCount = 0;
        std::vector<const PassMaterial*> m_Passes; // by the pass's number; null where it has none
    };

    bool CreateWorld(rhi::Device& Device, std::span<const K_MATH::CMatrix> Worlds);
    MaterialParameters CreateParameters(rhi::Device& Device, const IAssetMaterialV2& Material) const;
    std::unique_ptr<PassMaterial> CreatePass(rhi::Device& Device, const MaterialParameters& Source,
                                             const MaterialPipelineInitializerBase& Pass, const MeshVariation& Variation) const;

    const ResMesh* m_pMesh = nullptr;
    bool m_bIsInstanced = false;
    uint32_t m_InstanceCount = 1;
    K_MATH::BoundingBox m_WorldBox;
    rhi::RefPtr<rhi::ConstantBufferView> m_MeshConstants;  // SystemCbMesh
    rhi::RefPtr<rhi::BufferView> m_InstanceTransforms;     // SystemBuffInstanceTrans
    rhi::RefPtr<rhi::BufferView> m_InstanceIndices;        // SystemBuffInstanceIndex
    std::vector<MaterialParameters> m_Materials;           // by the mesh's slots
    std::vector<std::unique_ptr<PassMaterial>> m_PassMaterials;
    std::vector<Part> m_Parts;
};

} // namespace tp::gx
