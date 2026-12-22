#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "libtp/gx/Material.h"
#include "libtp/gx/MeshHead.h"
#include "libtp/rhi/DescriptorSet.h"
#include "libtp/rhi/PipelineState.h"

namespace tp::gx
{

/** @brief The switches a mesh sets for its materials ("TPSVAR_ENABLE_INSTANCING"). */
struct VariantOverride
{
    const char* m_Name;
    int32_t m_Value;
};

/** @brief What a pipeline depends on besides the material: a shape's vertices and the mesh's switches. */
struct MeshVariation
{
    std::span<const VariantOverride> m_Overrides;
    uint32_t m_InfluencesPerVertex = 0;
    bool m_bFullPrecisionUv = false; // byte +0x29 of the mesh's header: 32-bit texture coordinates instead of 16
};

/** @brief A vertex stream a pipeline reads: its place in the list is its slot. In 0x14084DB20 (read). */
struct VertexStream
{
    MeshSemantic m_Semantic;
    uint32_t m_SemanticIndex;
};

/** @brief A material ready for one pass. Class name from RTTI; what it holds is read in 0x14084D300. */
struct ScenePassPipeline
{
    rhi::RefPtr<rhi::PipelineState> m_State;
    rhi::RefPtr<rhi::DescriptorSetLayout> m_Layout;
    std::vector<VertexStream> m_Streams;
};

/**
 * @brief Makes a material's pipeline for one pass. Class name and slots from RTTI. The renderer registers one for each pass that draws
 * meshes (0x1407EACF0, read), so that tp::gx need not know which passes there are.
 */
class MaterialPipelineInitializerBase
{
public:
    /** @brief Which of tp::gx's fixed samplers reads the textures that have none of their own. Slot 1 (read). */
    enum class PassSampler : int32_t
    {
        Default = -1, // the player's setting for filtering
        PointWrap = 0,
        LinearWrap = 1,
        AnisotropicWrap = 2,
        PointClamp = 3,
        LinearClamp = 4,
        AnisotropicClamp = 5,
        Shadow = 6,        // compares: 1 where the depth of the map is not nearer; outside of the map nothing is in the shadow
        ReverseShadow = 7, // the same for maps in which near is 1
        Count = 8,
    };

    virtual ~MaterialPipelineInitializerBase(void) = default;

    /** @brief The pass's name in the master materials ("gbuffer_pass"). */
    virtual const char* GetPassName(void) const noexcept = 0;
    virtual PassSampler GetSampler(void) const noexcept { return PassSampler::Default; }

    /** @brief Null when the pass has nothing to do with the material, or when a shader for it is missing. Slot 0. */
    virtual std::unique_ptr<ScenePassPipeline> Create(rhi::Device& Device, const IAssetMaterialV2& Material,
                                                      const MeshVariation& Variation) const = 0;
};

/** @brief Registers a pass; its number is the order of registering. In 0x1407EACF0 (read). The object has to live on. */
void RegisterMaterialPass(const MaterialPipelineInitializerBase& Pass);

std::span<const MaterialPipelineInitializerBase* const> GetMaterialPasses(void) noexcept;

} // namespace tp::gx
