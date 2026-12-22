#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "libtp/gx/Material.h"
#include "libtp/gx/MeshHead.h"
#include "libtp/rhi/DescriptorSet.h"
#include "libtp/rhi/PipelineState.h"

namespace tp::rs
{

/** @brief The passes that draw scene meshes with their own materials, in the order they are registered in. 0x1407EACF0 (read). */
enum class MaterialPass : uint32_t
{
    PreZ,
    GBuffer,
    Shadow,
    DualParaboloidShadow,
    Transparent,
    Distortion,
    DistortionTransparent,
    Count,
};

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
    gx::MeshSemantic m_Semantic;
    uint32_t m_SemanticIndex;
};

/** @brief A material ready for one pass. Retail's tp::gx::ScenePassPipeline (RTTI) holds the same. */
struct MaterialPipeline
{
    rhi::RefPtr<rhi::PipelineState> m_State;
    rhi::RefPtr<rhi::DescriptorSetLayout> m_Layout;
    std::vector<VertexStream> m_Streams;
};

/**
 * @brief Makes a material's pipeline for one pass: chooses the shaders by its switches and sets the fixed state. Class name and slots
 * from RTTI; the seven classes below differ in which materials they take and in the state.
 */
class MaterialPSOInitializer
{
public:
    virtual ~MaterialPSOInitializer(void) = default;

    /** @brief The pass's name in the master materials ("gbuffer_pass"). */
    virtual const char* GetPassName(void) const noexcept = 0;

    /** @brief Whether materials with such flags are drawn in the pass. Slot 2. */
    virtual bool IsTarget(const gx::MaterialFlags& Flags) const noexcept = 0;

    /** @brief Null when the pass has nothing to do with the material, or when a shader for it is missing. 0x1408A0920 (read). */
    std::unique_ptr<MaterialPipeline> Create(rhi::Device& Device, const gx::IAssetMaterialV2& Material,
                                             const MeshVariation& Variation) const;

    /** @brief Which of a program's switches are how for a material. In 0x1408A0920, 0x14084DD30 and 0x14084DC90 (read). */
    gx::VariantValues ChooseVariants(const gx::AssetPassProgram& Program, const gx::IAssetMaterialV2& Material,
                                     const MeshVariation& Variation) const;

    static const MaterialPSOInitializer& Get(MaterialPass Pass) noexcept;

protected:
    /** @brief The pass's own switches. Slot 3. */
    virtual void SetShaderVariants(const gx::AssetPassProgram&, gx::VariantValues&) const {}

    /** @brief The fixed state; the shaders are in Desc already. Slot 4. */
    virtual void BuildPipelineDesc(const gx::MaterialFlags& Flags, const gx::AssetPassProgram& Program, const gx::IAssetMaterialV2& Material,
                                   rhi::PipelineDesc& Desc) const = 0;
};

} // namespace tp::rs
