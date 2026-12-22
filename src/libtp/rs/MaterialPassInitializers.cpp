#include "libtp/rs/MaterialPassInitializers.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <string_view>

#include "capgras/Log.h"

namespace tp::rs
{

// ---- The fixed states ----------------------------------------------------------------------------------------------

/** @brief The tables at 0x14152BB18, 40 bytes each (read). */
static constexpr D3D11_RENDER_TARGET_BLEND_DESC MakeBlend(D3D11_BLEND Source, D3D11_BLEND Target, D3D11_BLEND_OP Operation,
                                                          D3D11_BLEND SourceAlpha, D3D11_BLEND TargetAlpha) noexcept
{
    // Retail uses the operation of the colours for the alpha as well (0x1407A62F0, read).
    return { TRUE, Source, Target, Operation, SourceAlpha, TargetAlpha, Operation, D3D11_COLOR_WRITE_ENABLE_ALL };
}

static constexpr D3D11_RENDER_TARGET_BLEND_DESC kOpaque = { FALSE,
                                                            D3D11_BLEND_ONE,
                                                            D3D11_BLEND_ZERO,
                                                            D3D11_BLEND_OP_ADD,
                                                            D3D11_BLEND_ONE,
                                                            D3D11_BLEND_ZERO,
                                                            D3D11_BLEND_OP_ADD,
                                                            D3D11_COLOR_WRITE_ENABLE_ALL };
static constexpr D3D11_RENDER_TARGET_BLEND_DESC kAlpha = // 0x14152BB40
    MakeBlend(D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA);
static constexpr D3D11_RENDER_TARGET_BLEND_DESC kAdd = // 0x14152BB68
    MakeBlend(D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_ONE, D3D11_BLEND_OP_ADD, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_ONE);
static constexpr D3D11_RENDER_TARGET_BLEND_DESC kPremultiplied = // 0x14152BB90
    MakeBlend(D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA);
static constexpr D3D11_RENDER_TARGET_BLEND_DESC kMultiply = // 0x14152BBB8
    MakeBlend(D3D11_BLEND_ZERO, D3D11_BLEND_SRC_COLOR, D3D11_BLEND_OP_ADD, D3D11_BLEND_ZERO, D3D11_BLEND_SRC_ALPHA);
static constexpr D3D11_RENDER_TARGET_BLEND_DESC kSubtract = // 0x14152BBE0
    MakeBlend(D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_ONE, D3D11_BLEND_OP_REV_SUBTRACT, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_ONE);

/** @brief Only the first target is blended; the presets have the opaque state for the other seven (0x1408AB890, read at its callers). */
static void SetBlend(rhi::PipelineDesc& Desc, const D3D11_RENDER_TARGET_BLEND_DESC& First) noexcept
{
    std::fill(std::begin(Desc.m_BlendTargets), std::end(Desc.m_BlendTargets), kOpaque);
    Desc.m_BlendTargets[0] = First;
    Desc.m_BlendTargetCount = rhi::PipelineDesc::kMaxTargets;
}

static void SetNoColour(rhi::PipelineDesc& Desc) noexcept
{
    SetBlend(Desc, kOpaque);
    Desc.m_BlendTargets[0].RenderTargetWriteMask = 0;
}

/** @brief The tables at 0x14152B968, 48 bytes each (read): none uses the stencil. */
static void SetDepth(rhi::PipelineDesc& Desc, bool IsWritten, D3D11_COMPARISON_FUNC Function) noexcept
{
    Desc.m_bDepthTest = true;
    Desc.m_bDepthWrite = IsWritten;
    Desc.m_DepthFunction = Function;
}

/** @brief 0x14152BD10, or 0x14152BCD0 for a two-sided material (read). */
static void SetRasterizer(rhi::PipelineDesc& Desc, const gx::MaterialFlags& Flags) noexcept
{
    Desc.m_FillMode = D3D11_FILL_SOLID;
    Desc.m_CullMode = Flags.m_bTwoSided != 0 ? D3D11_CULL_NONE : D3D11_CULL_BACK;
    Desc.m_bFrontCounterClockwise = false;
    Desc.m_bDepthClip = true;
    Desc.m_bScissor = true;
}

static bool IsTransparent(const gx::MaterialFlags& Flags) noexcept
{
    return Flags.m_Blend >= gx::MaterialBlend::Transparent_maybe;
}

/** @brief Whether the shape of what is drawn is up to the pixel shader. In 0x1408A19D0 and 0x1408A1BD0 (read). */
static bool NeedsPixelShader(const gx::MaterialFlags& Flags, const gx::AssetPassProgram& Program,
                             std::initializer_list<const char*> Switches) noexcept
{
    return Flags.m_Blend == gx::MaterialBlend::AlphaTest || Flags.m_bWritesDepth != 0 ||
           std::any_of(Switches.begin(), Switches.end(), [&Program](const char* Name) { return Program.HasVariant(Name); });
}

// ---- The passes ----------------------------------------------------------------------------------------------------

/** @brief The depth of everything solid, so that the G-buffer is drawn once per pixel. */
class PreZPassInitializer final : public MaterialPSOInitializer
{
public:
    const char* GetPassName(void) const noexcept override { return "pre_z_pass"; }
    PassSampler GetSampler(void) const noexcept override { return PassSampler::LinearWrap; }

    /** @brief 0x1408A1020 (read), shared with the G-buffer. */
    bool IsTarget(const gx::MaterialFlags& Flags) const noexcept override { return !IsTransparent(Flags); }

protected:
    /** @brief 0x1408A19D0 (read). */
    void BuildPipelineDesc(const gx::MaterialFlags& Flags, const gx::AssetPassProgram& Program, const gx::IAssetMaterialV2&,
                           rhi::PipelineDesc& Desc) const override
    {
        SetRasterizer(Desc, Flags);
        SetNoColour(Desc);
        SetDepth(Desc, true, D3D11_COMPARISON_LESS_EQUAL);

        if (!NeedsPixelShader(Flags, Program, { "TPSVAR_ENABLE_DITHER", "TPSVAR_ENABLE_SCANLINE", "TPSVAR_ENABLE_ALPHA_DISSOLVE" }))
        {
            Desc.m_PixelShader.Reset();
        }
    }
};

/** @brief Five targets, tested against the depth that is there. */
class GBufferPassInitializer final : public MaterialPSOInitializer
{
public:
    const char* GetPassName(void) const noexcept override { return "gbuffer_pass"; }
    bool IsTarget(const gx::MaterialFlags& Flags) const noexcept override { return !IsTransparent(Flags); }

protected:
    /** @brief 0x1408A1040 (read). */
    void SetShaderVariants(const gx::AssetPassProgram& Program, gx::VariantValues& Values) const override
    {
        Program.SetVariant(Values, "TPSVAR_ENABLE_ENLIGHTEN", 1);
    }

    /** @brief 0x1408A1800 (read). */
    void BuildPipelineDesc(const gx::MaterialFlags& Flags, const gx::AssetPassProgram&, const gx::IAssetMaterialV2&,
                           rhi::PipelineDesc& Desc) const override
    {
        SetRasterizer(Desc, Flags);
        SetBlend(Desc, kOpaque);
        SetDepth(Desc, false, D3D11_COMPARISON_EQUAL);
    }
};

/** @brief 0x1408A1000 (read), of both shadow passes. */
static bool CastsShadow(const gx::MaterialFlags& Flags) noexcept
{
    return !IsTransparent(Flags) && Flags.m_bCastsShadow != 0;
}

/** @brief Shadow maps are nearer with larger numbers, and what lies before the light's near plane is kept. */
class ShadowPassInitializer final : public MaterialPSOInitializer
{
public:
    const char* GetPassName(void) const noexcept override { return "shadow_pass"; }
    PassSampler GetSampler(void) const noexcept override { return PassSampler::LinearWrap; }
    bool IsTarget(const gx::MaterialFlags& Flags) const noexcept override { return CastsShadow(Flags); }

protected:
    /** @brief 0x1408A1BD0 (read). */
    void BuildPipelineDesc(const gx::MaterialFlags& Flags, const gx::AssetPassProgram& Program, const gx::IAssetMaterialV2&,
                           rhi::PipelineDesc& Desc) const override
    {
        SetRasterizer(Desc, Flags);
        Desc.m_bDepthClip = false;
        SetNoColour(Desc);
        SetDepth(Desc, true, D3D11_COMPARISON_GREATER);

        if (!NeedsPixelShader(Flags, Program, { "TPSVAR_ENABLE_DITHER", "TPSVAR_ENABLE_ALPHA_DISSOLVE" }))
        {
            Desc.m_PixelShader.Reset();
        }
    }
};

/** @brief The shadows of a point light, in two half spheres. */
class DpShadowPassInitializer final : public MaterialPSOInitializer
{
public:
    const char* GetPassName(void) const noexcept override { return "dp_shadow_pass"; }
    bool IsTarget(const gx::MaterialFlags& Flags) const noexcept override { return CastsShadow(Flags); }

protected:
    /** @brief 0x1408A1620 (read). */
    void BuildPipelineDesc(const gx::MaterialFlags& Flags, const gx::AssetPassProgram&, const gx::IAssetMaterialV2&,
                           rhi::PipelineDesc& Desc) const override
    {
        SetRasterizer(Desc, Flags);
        SetNoColour(Desc);
        SetDepth(Desc, true, D3D11_COMPARISON_GREATER);
    }
};

class TransparentPassInitializer final : public MaterialPSOInitializer
{
public:
    const char* GetPassName(void) const noexcept override { return "tr_pass"; }

    /** @brief 0x1408A1030 (read). */
    bool IsTarget(const gx::MaterialFlags& Flags) const noexcept override { return IsTransparent(Flags); }

protected:
    /** @brief 0x1408A1E00 (read). */
    void BuildPipelineDesc(const gx::MaterialFlags& Flags, const gx::AssetPassProgram&, const gx::IAssetMaterialV2&,
                           rhi::PipelineDesc& Desc) const override
    {
        // By the blend mode, from 2 on. Beyond 5 retail leaves the state unset.
        static constexpr D3D11_RENDER_TARGET_BLEND_DESC kBlends[] = { kAlpha, kAdd, kSubtract, kMultiply };
        const size_t Mode = static_cast<size_t>(Flags.m_Blend) - static_cast<size_t>(gx::MaterialBlend::Transparent_maybe);

        SetRasterizer(Desc, Flags);
        SetBlend(Desc, Mode < std::size(kBlends) ? kBlends[Mode] : kOpaque);
        SetDepth(Desc, Flags.m_bWritesDepth != 0, D3D11_COMPARISON_LESS_EQUAL);
    }
};

/** @brief 0x1408A0FF0 (read), of both distortion passes. */
static bool Distorts(const gx::MaterialFlags& Flags) noexcept
{
    return Flags.m_bDistortion != 0;
}

class DistortionPassInitializer final : public MaterialPSOInitializer
{
public:
    const char* GetPassName(void) const noexcept override { return "distortion_pass"; }
    bool IsTarget(const gx::MaterialFlags& Flags) const noexcept override { return Distorts(Flags); }

protected:
    /** @brief 0x1408A1060 (read): by the name of the master material. */
    void BuildPipelineDesc(const gx::MaterialFlags& Flags, const gx::AssetPassProgram&, const gx::IAssetMaterialV2& Material,
                           rhi::PipelineDesc& Desc) const override
    {
        const std::string_view Master = Material.GetMasterName();
        const bool IsWater = Master == "rs_xlu_water" || Master == "rs_fresnel_distortion";
        const bool IsSolid = !IsWater && Master != "rs_glass" && Master != "rs_mat_heat_shimmer";

        SetRasterizer(Desc, Flags);
        SetBlend(Desc, Master == "rs_glass" ? kPremultiplied : IsWater ? kAlpha : kOpaque);
        SetDepth(Desc, IsSolid || Flags.m_bWritesDepth != 0, D3D11_COMPARISON_LESS_EQUAL);
    }
};

class DistortionTransparentPassInitializer final : public MaterialPSOInitializer
{
public:
    const char* GetPassName(void) const noexcept override { return "distortion_tr_pass"; }
    bool IsTarget(const gx::MaterialFlags& Flags) const noexcept override { return Distorts(Flags); }

protected:
    /** @brief 0x1408A1450 (read). */
    void BuildPipelineDesc(const gx::MaterialFlags& Flags, const gx::AssetPassProgram&, const gx::IAssetMaterialV2&,
                           rhi::PipelineDesc& Desc) const override
    {
        SetRasterizer(Desc, Flags);
        SetBlend(Desc, kAdd);
        SetDepth(Desc, false, D3D11_COMPARISON_LESS_EQUAL);
    }
};

const MaterialPSOInitializer& MaterialPSOInitializer::Get(MaterialPass Pass) noexcept
{
    static const PreZPassInitializer s_PreZ;
    static const GBufferPassInitializer s_GBuffer;
    static const ShadowPassInitializer s_Shadow;
    static const DpShadowPassInitializer s_DpShadow;
    static const TransparentPassInitializer s_Transparent;
    static const DistortionPassInitializer s_Distortion;
    static const DistortionTransparentPassInitializer s_DistortionTransparent;
    static const MaterialPSOInitializer* const s_All[] = { &s_PreZ,        &s_GBuffer,    &s_Shadow, &s_DpShadow,
                                                           &s_Transparent, &s_Distortion, &s_DistortionTransparent };
    static_assert(std::size(s_All) == static_cast<size_t>(MaterialPass::Count));

    return *s_All[static_cast<size_t>(Pass)];
}

void MaterialPSOInitializer::RegisterAll(void)
{
    for (uint32_t Pass = 0; Pass < static_cast<uint32_t>(MaterialPass::Count); ++Pass)
    {
        gx::RegisterMaterialPass(Get(static_cast<MaterialPass>(Pass)));
    }
}

// ---- The vertices --------------------------------------------------------------------------------------------------

/** @brief The semantics in the order of gx::MeshSemantic (0x14151C150 with tp::rhi's own names of them, read). */
static constexpr const char* kSemantics[] = {
    "POSITION", "NORMAL", "TANGENT", "COLOR", "TEXCOORD", "BONEINDEX", "BONEWEIGHT", "LIGHTMAPUV",
};

/** @brief A stream's format as a tp::rhi number. 0x140878760 with the tables at 0x140CF1028 (read). */
static rhi::Format GetStreamFormat(const gx::VertexStream& Stream, const gx::MeshVariation& Variation) noexcept
{
    static constexpr uint32_t kFormats[] = { 4, 31, 31, 28, 18, 30, 0, 7 };
    static constexpr uint32_t kFullPrecisionUv = 7;
    static constexpr uint32_t kWeightFormats[] = { 10, 7, 4, 1 }; // for one to four floats
    static constexpr uint32_t kWeightsPerStream = 4;

    if (Stream.m_Semantic == gx::MeshSemantic::BoneWeight)
    {
        // One weight fewer than bones. With less than one retail counts below zero and lands at four.
        const uint32_t Last = Variation.m_InfluencesPerVertex - kWeightsPerStream * Stream.m_SemanticIndex - 2;

        return static_cast<rhi::Format>(kWeightFormats[std::min<uint32_t>(Last, std::size(kWeightFormats) - 1)]);
    }

    if (Stream.m_Semantic == gx::MeshSemantic::TexCoord && Variation.m_bFullPrecisionUv)
    {
        return static_cast<rhi::Format>(kFullPrecisionUv);
    }

    return static_cast<rhi::Format>(kFormats[static_cast<size_t>(Stream.m_Semantic)]);
}

/** @brief One stream for each input of the vertex shader; false for an input no mesh has. In 0x14084CC50 (read). */
static bool ListStreams(const rhi::Shader& Vertex, std::vector<gx::VertexStream>& Streams)
{
    for (const rhi::ShaderReflection::Input& Wanted : Vertex.GetReflection().m_Inputs)
    {
        const auto IsIt = [&Wanted](const char* Known) { return Wanted.m_Semantic == Known; };
        const auto Found = std::find_if(std::begin(kSemantics), std::end(kSemantics), IsIt);

        if (Found == std::end(kSemantics))
        {
            capgras::Log("a vertex shader wants %s%u, which meshes do not have", Wanted.m_Semantic.c_str(), Wanted.m_SemanticIndex);
            return false;
        }

        Streams.push_back({ static_cast<gx::MeshSemantic>(Found - std::begin(kSemantics)), Wanted.m_SemanticIndex });
    }

    return true;
}

// ---- Putting it together -------------------------------------------------------------------------------------------

gx::VariantValues MaterialPSOInitializer::ChooseVariants(const gx::AssetPassProgram& Program, const gx::IAssetMaterialV2& Material,
                                                         const gx::MeshVariation& Variation) const
{
    const gx::MaterialFlags Flags = Material.GetFlags();
    gx::VariantValues Values = Program.GetDefaults();

    for (size_t Index = 0; Index < Values.size(); ++Index)
    {
        Material.FindVariant(Program.GetVariants()[Index].m_Name.m_Hash, Values[Index]);
    }

    for (const gx::VariantOverride& Set : Variation.m_Overrides)
    {
        Program.SetVariant(Values, Set.m_Name, Set.m_Value);
    }

    Program.Correct(Values);

    if (Variation.m_InfluencesPerVertex > 0)
    {
        Program.SetVariant(Values, "TPSVAR_BONE_INFLUENCE_COUNT", static_cast<int32_t>(Variation.m_InfluencesPerVertex));
    }

    if (Flags.m_Blend == gx::MaterialBlend::AlphaTest)
    {
        Program.SetVariant(Values, "TPSVAR_ENABLE_ALPHA_TEST", 1);
    }

    if (Flags.m_bWritesDepth != 0)
    {
        Program.SetVariant(Values, "TPSVAR_ENABLE_DEPTH_OUTPUT", 1);
    }

    if (Flags.m_bDistortion != 0)
    {
        Program.SetVariant(Values, "TPSVAR_ENABLE_DISTORTION", 1);
    }

    SetShaderVariants(Program, Values);

    return Values;
}

std::unique_ptr<gx::ScenePassPipeline> MaterialPSOInitializer::Create(rhi::Device& Device, const gx::IAssetMaterialV2& Material,
                                                                      const gx::MeshVariation& Variation) const
{
    const gx::AssetPassProgram* Program = Material.FindPassProgram(GetPassName());
    const gx::MaterialFlags Flags = Material.GetFlags();

    if (Program == nullptr || !IsTarget(Flags))
    {
        return nullptr;
    }

    const gx::tpGxPassProgram::Entry* Entry = Program->FindEntry(ChooseVariants(*Program, Material, Variation));

    if (Entry == nullptr)
    {
        capgras::Log("%s has no shader for the switches of a material of %s: it is not drawn there", GetPassName(),
                     Material.GetMasterName());
    }

    const gx::AssetPassProgram::Shaders Shaders = Entry != nullptr ? Program->GetShaders(*Entry) : gx::AssetPassProgram::Shaders();
    auto Pipeline = std::make_unique<gx::ScenePassPipeline>();

    if (!Shaders.m_Vertex || !ListStreams(*Shaders.m_Vertex, Pipeline->m_Streams))
    {
        return nullptr;
    }

    std::vector<D3D11_INPUT_ELEMENT_DESC> Elements;

    for (const gx::VertexStream& Stream : Pipeline->m_Streams)
    {
        const UINT Slot = static_cast<UINT>(Elements.size());
        const DXGI_FORMAT Format = rhi::GetDxgiFormat(GetStreamFormat(Stream, Variation));
        const char* const Name = kSemantics[static_cast<size_t>(Stream.m_Semantic)];
        Elements.push_back({ Name, Stream.m_SemanticIndex, Format, Slot, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 });
    }

    rhi::PipelineDesc Desc;
    Desc.m_VertexShader = Shaders.m_Vertex;
    Desc.m_PixelShader = Shaders.m_Pixel;
    Desc.m_InputElements = Elements;
    BuildPipelineDesc(Flags, *Program, Material, Desc);

    Pipeline->m_State = Device.CreatePipelineState(Desc);

    if (!Pipeline->m_State)
    {
        return nullptr;
    }

    Pipeline->m_Layout = rhi::RefPtr<rhi::DescriptorSetLayout>::Adopt(new rhi::DescriptorSetLayout(*Pipeline->m_State));

    return Pipeline;
}

} // namespace tp::rs
