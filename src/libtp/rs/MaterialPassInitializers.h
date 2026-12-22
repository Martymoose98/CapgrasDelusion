#pragma once

#include <cstdint>
#include <memory>

#include "libtp/gx/MaterialPipeline.h"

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

/**
 * @brief Makes a material's pipeline for one pass: chooses the shaders by its switches and sets the fixed state. Class name and slots
 * from RTTI; the seven classes below differ in which materials they take and in the state.
 */
class MaterialPSOInitializer : public gx::MaterialPipelineInitializerBase
{
public:
    /** @brief Whether materials with such flags are drawn in the pass. Slot 2. */
    virtual bool IsTarget(const gx::MaterialFlags& Flags) const noexcept = 0;

    /** @brief Null when the pass has nothing to do with the material, or when a shader for it is missing. 0x1408A0920 (read). */
    std::unique_ptr<gx::ScenePassPipeline> Create(rhi::Device& Device, const gx::IAssetMaterialV2& Material,
                                                  const gx::MeshVariation& Variation) const override;

    /** @brief Which of a program's switches are how for a material. In 0x1408A0920, 0x14084DD30 and 0x14084DC90 (read). */
    gx::VariantValues ChooseVariants(const gx::AssetPassProgram& Program, const gx::IAssetMaterialV2& Material,
                                     const gx::MeshVariation& Variation) const;

    static const MaterialPSOInitializer& Get(MaterialPass Pass) noexcept;

    /** @brief Registers all seven, in the order of MaterialPass. 0x1407EACF0 (read). */
    static void RegisterAll(void);

protected:
    /** @brief The pass's own switches. Slot 3. */
    virtual void SetShaderVariants(const gx::AssetPassProgram&, gx::VariantValues&) const {}

    /** @brief The fixed state; the shaders are in Desc already. Slot 4. */
    virtual void BuildPipelineDesc(const gx::MaterialFlags& Flags, const gx::AssetPassProgram& Program, const gx::IAssetMaterialV2& Material,
                                   rhi::PipelineDesc& Desc) const = 0;
};

} // namespace tp::rs
