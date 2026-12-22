#include "game/TitleSceneView.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <numbers>
#include <span>
#include <string>

#include <d3dcompiler.h>

#include "capgras/Log.h"
#include "game/TitleSceneShaders.h"
#include "libtp/gx/GxRenderSystem.h"
#include "libtp/gx/PfxSystem.h"
#include "libtp/gx/ResTexture.h"
#include "libtp/res/ResXonAssetParam.h"

using tp::gx::GxRenderSystem;
using tp::gx::MeshSemantic;
using tp::gx::tpGxMaterialInstanceV2;
using tp::gx::tpGxMeshHead;
using tp::rhi::RefPtr;

static constexpr tp::rhi::Format kColorFormat = static_cast<tp::rhi::Format>(13); // R16G16B16A16_FLOAT
static constexpr tp::rhi::Format kDepthFormat = static_cast<tp::rhi::Format>(49); // D32_FLOAT, as in retail's G-buffer pass
static constexpr uint32_t kSampleCount = 4;                                       // the shader source has the same number
static constexpr uint32_t kFullScreenVertices = 3;
static constexpr uint32_t kMaxAnisotropy = 8;
static constexpr float kFarDepth = 1.0f;
static constexpr float kColorGamma = 2.2f;     // the power of a light's colour: 0x1408B96D8 with 0x140D4F09C (read)
static constexpr float kWaterHeight = 0.0f;    // of msh_spl_msh_water (measured)
static constexpr float kMirrorOverlap = 0.02f; // metres below the water that the mirrored view still draws, against a gap at the edge

static constexpr float kExposureBase = 1.2f; // of the exposure at an EV of 0, 0x1408933F0 (read)

/** @brief A light ends where it is no brighter than this: 2^(EV - 3) with an EV of 2. 0x140893510 with 0x14151DA34 (read). */
static constexpr float kCutOffLuminance = 0.5f;

/**
 * @brief What a light's intensity is divided by: a spot light's by pi, a point light's by the 4 * pi of the whole sphere. In
 * rs_tile_based_deferred_c, which lights the title's groups of lights (read).
 */
static constexpr float kSpotLightFactor = std::numbers::inv_pi_v<float>;
static constexpr float kPointLightFactor = std::numbers::inv_pi_v<float> / 4.0f;

/** @brief The texture registers of the materials in TitleSceneShaders.h. */
enum MaterialRegister : uint32_t
{
    MaterialRegister_BaseColor = 0,
    MaterialRegister_Orm = 1,
    MaterialRegister_Normal = 2,
    MaterialRegister_Emissive = 3,
    MaterialRegister_SecondNormal = 3,
    MaterialRegister_FoamColor = 4,
    MaterialRegister_FoamMask = 5,
    MaterialRegister_Reflection = 6,
};

/** @brief The attributes the mesh shader reads, by the slot of their buffer, and the size of one in every file (measured). */
struct VertexAttribute
{
    const char* m_Name;
    MeshSemantic m_Semantic;
    uint32_t m_Stride;
};

static constexpr VertexAttribute kVertexAttributes[] = {
    { "POSITION", MeshSemantic::Position, 12 },
    { "NORMAL", MeshSemantic::Normal, 4 },
    { "TANGENT", MeshSemantic::Tangent, 4 },
    { "TEXCOORD", MeshSemantic::TexCoord, 4 },
};

static RefPtr<tp::rhi::Shader> CompileShader(tp::rhi::StageMask Stage, const char* Entry)
{
    static constexpr UINT kFlags = D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_WARNINGS_ARE_ERRORS | D3DCOMPILE_OPTIMIZATION_LEVEL3;

    const char* Profile = Stage == tp::rhi::StageMask_Vertex ? "vs_5_0" : "ps_5_0";
    Microsoft::WRL::ComPtr<ID3DBlob> Bytecode;
    Microsoft::WRL::ComPtr<ID3DBlob> Errors;
    const HRESULT Result = D3DCompile(kTitleSceneShaderSource, sizeof(kTitleSceneShaderSource) - 1, "title_scene", nullptr, nullptr, Entry,
                                      Profile, kFlags, 0, &Bytecode, &Errors);

    if (FAILED(Result))
    {
        capgras::Log("%s: %s", Entry, Errors != nullptr ? static_cast<const char*>(Errors->GetBufferPointer()) : "no compiler");
        return {};
    }

    const std::span Bytes(static_cast<const uint8_t*>(Bytecode->GetBufferPointer()), Bytecode->GetBufferSize());

    return GxRenderSystem::GetInstance().GetDevice().CreateShader(Stage, Bytes);
}

/** @brief The factor of every light, gExposureNormalizeFactor. 0x1408933F0 (read). */
static float GetExposure(float Ev)
{
    return 1.0f / (kExposureBase * std::exp2(Ev));
}

static RefPtr<tp::rhi::DescriptorSet> CreateDescriptorSet(void)
{
    return RefPtr<tp::rhi::DescriptorSet>::Adopt(new tp::rhi::DescriptorSet());
}

// ---- Set-up --------------------------------------------------------------------------------------------------------

bool TitleSceneView::Initialize(const TitleScene& Scene)
{
    m_pScene = &Scene;
    m_EnvironmentFiles.Load();
    m_BloomShaders = tp::fwk::ResourceManager::GetInstance().Load(tp::gx::PfxSystem::kShaderPackName);

    if (!CreatePipelines())
    {
        Finalize();
        return false;
    }

    capgras::NotBuilt(0x1408AAE90, "tp::rs::PassSsrCompute: the water mirrors a second view instead, the weapons mirror nothing");

    return true;
}

bool TitleSceneView::IsLoading(void) const
{
    const bool AreFilesLoading = m_EnvironmentFiles.IsLoading() || (m_BloomShaders && m_BloomShaders->IsLoading());

    return m_pScene != nullptr && (m_pScene->IsLoading() || AreFilesLoading);
}

/** @brief What the title's record says about the picture. 0x140362D60 takes it in, 0x14035A120 hands it to the renderer (read). */
bool TitleSceneView::ReadSettings(void)
{
    const StageEnvironmentRecord* Stage = m_EnvironmentFiles.FindStage(StageId::Title);
    const tp::gx::DisplayMapSetting* DisplayMap =
        Stage != nullptr ? m_EnvironmentFiles.FindDisplayMapSetting(Stage->m_DisplayMapIndex) : nullptr;
    m_pBloomSetting = Stage != nullptr ? m_EnvironmentFiles.FindBloomSetting(Stage->m_BloomIndex) : nullptr;

    if (DisplayMap == nullptr || m_pBloomSetting == nullptr || !m_BloomShaders || !m_BloomShaders->IsReady())
    {
        return false;
    }

    // The game's own files have neither for the title.
    if (Stage->m_Exposure.m_bIsAutomatic != 0)
    {
        capgras::NotBuilt(0x1408935E0, "the automatic exposure");
    }

    if (DisplayMap->m_Kind != tp::gx::DisplayMapKind::None)
    {
        capgras::Log("the title scene is drawn without the curve that its display map asks for");
    }

    m_Exposure = GetExposure(Stage->m_ManualEv);
    m_ReflectionIntensity = Stage->m_Reflections.m_bEnabled != 0 ? Stage->m_Reflections.m_Intensity : 0.0f;

    return m_Bloom.Initialize(GxRenderSystem::GetInstance().GetDevice(), *m_BloomShaders);
}

void TitleSceneView::Finalize(void)
{
    m_Bloom.Finalize();
    m_pBloomSetting = nullptr;
    m_BloomShaders = {};
    m_EnvironmentFiles.Finalize();
    m_Items.clear();
    m_ResolveDescriptors.Reset();
    m_PictureDescriptors.Reset();
    m_ViewDescriptors = {};
    m_Targets = {};
    m_Resolved = {};
    m_ViewConstants = {};
    m_Pipelines = {};
    m_ResolvePipeline.Reset();
    m_PicturePipeline.Reset();
    m_MaterialSampler.Reset();
    m_ScreenSampler.Reset();
    m_Width = 0;
    m_Height = 0;
    m_bCollected = false;
    m_bEffectsCollected = false;
    m_pScene = nullptr;
}

bool TitleSceneView::CreatePipelines(void)
{
    static_assert(sizeof(ViewConstants) % 16 == 0 && sizeof(MaterialConstants) % 16 == 0); // Direct3D's unit for constants

    tp::rhi::Device& Device = GxRenderSystem::GetInstance().GetDevice();

    tp::rhi::PipelineDesc Picture;
    Picture.m_VertexShader = CompileShader(tp::rhi::StageMask_Vertex, "ScreenVs");
    Picture.m_PixelShader = CompileShader(tp::rhi::StageMask_Pixel, "PicturePs");

    if (!Picture.m_VertexShader || !Picture.m_PixelShader || !CreateMeshPipelines())
    {
        return false;
    }

    m_PicturePipeline = Device.CreatePipelineState(Picture);

    Picture.m_PixelShader = CompileShader(tp::rhi::StageMask_Pixel, "ResolvePs");

    if (!Picture.m_PixelShader)
    {
        return false;
    }

    m_ResolvePipeline = Device.CreatePipelineState(Picture);

    tp::rhi::SamplerDesc Repeating;
    Repeating.m_AddressU = 0;
    Repeating.m_AddressV = 0;
    Repeating.m_MaxAnisotropy = kMaxAnisotropy;
    m_MaterialSampler = Device.CreateSampler(Repeating);
    m_ScreenSampler = Device.CreateSampler(tp::rhi::SamplerDesc());

    bool IsComplete = m_PicturePipeline && m_ResolvePipeline && m_MaterialSampler && m_ScreenSampler;

    for (RefPtr<tp::rhi::Buffer>& Constants : m_ViewConstants)
    {
        tp::rhi::BufferDesc Desc;
        Desc.m_Size = sizeof(ViewConstants);
        Desc.m_VersionCount = kFramesInFlight;
        Constants = Device.CreateBuffer(Desc);
        IsComplete = IsComplete && Constants;
    }

    return IsComplete;
}

/** @brief A pipeline for every view, kind of material and way of culling. */
bool TitleSceneView::CreateMeshPipelines(void)
{
    static constexpr const char* kPixelEntries[] = { "StandardPs", "WaterPs", "TransparentPs" }; // by Kind

    D3D11_INPUT_ELEMENT_DESC Elements[_countof(kVertexAttributes)] = {};

    for (uint32_t Slot = 0; Slot < _countof(kVertexAttributes); ++Slot)
    {
        const VertexAttribute& Attribute = kVertexAttributes[Slot];
        Elements[Slot].SemanticName = Attribute.m_Name;
        Elements[Slot].Format = tp::rhi::GetDxgiFormat(tp::gx::GetStreamFormat(Attribute.m_Semantic, Attribute.m_Stride));
        Elements[Slot].InputSlot = Slot;
        Elements[Slot].InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
    }

    tp::rhi::PipelineDesc Desc;
    Desc.m_VertexShader = CompileShader(tp::rhi::StageMask_Vertex, "MeshVs");
    Desc.m_InputElements = Elements;
    Desc.m_bDepthTest = true;

    for (size_t KindIndex = 0; KindIndex < _countof(kPixelEntries); ++KindIndex)
    {
        const bool IsTransparent = static_cast<Kind>(KindIndex) == Kind::Transparent;
        Desc.m_PixelShader = CompileShader(tp::rhi::StageMask_Pixel, kPixelEntries[KindIndex]);
        Desc.m_Blend = IsTransparent ? tp::rhi::BlendMode::Alpha : tp::rhi::BlendMode::Opaque;
        Desc.m_bDepthWrite = !IsTransparent;

        if (!Desc.m_VertexShader || !Desc.m_PixelShader)
        {
            return false;
        }

        for (size_t ViewIndex = 0; ViewIndex < m_Pipelines.size(); ++ViewIndex)
        {
            for (const bool IsTwoSided : { false, true })
            {
                // Retail's rasterizer presets 0x14152BD10 and 0x14152BCD0 (read); a mirror turns the triangles round.
                Desc.m_CullMode = IsTwoSided ? D3D11_CULL_NONE : D3D11_CULL_BACK;
                Desc.m_bFrontCounterClockwise = static_cast<View>(ViewIndex) == View::Mirror;

                RefPtr<tp::rhi::PipelineState>& Pipeline = m_Pipelines[ViewIndex][KindIndex][IsTwoSided];
                Pipeline = GxRenderSystem::GetInstance().GetDevice().CreatePipelineState(Desc);

                if (!Pipeline)
                {
                    return false;
                }
            }
        }
    }

    return true;
}

bool TitleSceneView::CreateTarget(Target& Result, uint32_t Width, uint32_t Height, uint32_t SampleCount, bool HasDepth)
{
    tp::rhi::Device& Device = GxRenderSystem::GetInstance().GetDevice();
    RefPtr<tp::rhi::DepthStencilView> DepthTarget;

    tp::rhi::TextureDesc Desc;
    Desc.m_Flags = tp::rhi::TextureFlag_RenderTarget | tp::rhi::TextureFlag_ShaderResource;
    Desc.m_Width = Width;
    Desc.m_Height = Height;
    Desc.m_Format = kColorFormat;
    Desc.m_SampleCount = SampleCount;
    const RefPtr<tp::rhi::Texture> Color = Device.CreateTexture("title_scene_color", Desc);

    if (!Color)
    {
        return false;
    }

    if (HasDepth)
    {
        Desc.m_Flags = tp::rhi::TextureFlag_DepthStencil;
        Desc.m_Format = kDepthFormat;
        const RefPtr<tp::rhi::Texture> Depth = Device.CreateTexture("title_scene_depth", Desc);
        DepthTarget = Depth ? Device.CreateDepthStencilView(*Depth) : RefPtr<tp::rhi::DepthStencilView>();

        if (!DepthTarget)
        {
            return false;
        }
    }

    const RefPtr<tp::rhi::RenderTargetView> ColorTarget = Device.CreateRenderTargetView(*Color);
    Result.m_View = Device.CreateTextureView(*Color);

    if (!ColorTarget || !Result.m_View)
    {
        return false;
    }

    Result.m_Lump = RefPtr<tp::rhi::DrawLump>::Adopt(new tp::rhi::DrawLump({ &ColorTarget, 1 }, DepthTarget));

    return true;
}

bool TitleSceneView::CreateTargets(uint32_t Width, uint32_t Height)
{
    // The lists that name the old ones may still be on their way.
    GxRenderSystem::GetInstance().WaitIdle();

    if (!CreateTarget(m_Targets[static_cast<size_t>(View::Mirror)], Width, Height, 1, true) ||
        !CreateTarget(m_Targets[static_cast<size_t>(View::Main)], Width, Height, kSampleCount, true) ||
        !CreateTarget(m_Resolved, Width, Height, 1, false) || !m_Bloom.CreateTargets(*m_pBloomSetting, m_Resolved.m_View, Width, Height))
    {
        return false;
    }

    m_Width = Width;
    m_Height = Height;

    return CreateDescriptors() && CreatePictureDescriptors();
}

bool TitleSceneView::CreateDescriptors(void)
{
    for (size_t ViewIndex = 0; ViewIndex < m_ViewDescriptors.size(); ++ViewIndex)
    {
        for (uint32_t Slot = 0; Slot < kFramesInFlight; ++Slot)
        {
            const RefPtr<tp::rhi::ConstantBufferView> Constants =
                GxRenderSystem::GetInstance().GetDevice().CreateConstantBufferView(*m_ViewConstants[ViewIndex], Slot);

            if (!Constants)
            {
                return false;
            }

            RefPtr<tp::rhi::DescriptorSet> Set = CreateDescriptorSet();
            Set->SetConstants(0, tp::rhi::StageMask_Vertex | tp::rhi::StageMask_Pixel, Constants);
            Set->SetSampler(0, tp::rhi::StageMask_Pixel, m_MaterialSampler);
            Set->SetSampler(1, tp::rhi::StageMask_Pixel, m_ScreenSampler);

            if (static_cast<View>(ViewIndex) == View::Main)
            {
                Set->SetTexture(MaterialRegister_Reflection, tp::rhi::StageMask_Pixel, m_Targets[static_cast<size_t>(View::Mirror)].m_View);
            }

            m_ViewDescriptors[ViewIndex][Slot] = std::move(Set);
        }
    }

    return true;
}

/** @brief For the two passes that read the scene. The bloom is not bound in the first: it is still to be drawn into then. */
bool TitleSceneView::CreatePictureDescriptors(void)
{
    static_assert(sizeof(PictureConstants) % 16 == 0);

    PictureConstants Constants = {};
    Constants.m_PixelSize[0] = 1.0f / static_cast<float>(m_Bloom.GetWidth());
    Constants.m_PixelSize[1] = 1.0f / static_cast<float>(m_Bloom.GetHeight());
    Constants.m_BloomFactor = m_Bloom.GetBlurFactor();
    Constants.m_SceneFactor = m_Bloom.GetBaseFactor();

    tp::rhi::Device& Device = GxRenderSystem::GetInstance().GetDevice();
    const RefPtr<tp::rhi::Buffer> Buffer = Device.CreateBuffer({ tp::rhi::BufferFlag_Constant, sizeof(Constants), 1, &Constants });
    const RefPtr<tp::rhi::ConstantBufferView> View = Buffer ? Device.CreateConstantBufferView(*Buffer, 0)
                                                            : RefPtr<tp::rhi::ConstantBufferView>();

    if (!View)
    {
        return false;
    }

    m_ResolveDescriptors = CreateDescriptorSet();
    m_ResolveDescriptors->SetTexture(0, tp::rhi::StageMask_Pixel, m_Targets[static_cast<size_t>(View::Main)].m_View);

    m_PictureDescriptors = CreateDescriptorSet();
    m_PictureDescriptors->SetConstants(0, tp::rhi::StageMask_Pixel, View);
    m_PictureDescriptors->SetTexture(0, tp::rhi::StageMask_Pixel, m_Targets[static_cast<size_t>(View::Main)].m_View);
    m_PictureDescriptors->SetTexture(1, tp::rhi::StageMask_Pixel, m_Bloom.GetResult());
    m_PictureDescriptors->SetSampler(0, tp::rhi::StageMask_Pixel, m_ScreenSampler);

    return true;
}

// ---- What is drawn -------------------------------------------------------------------------------------------------

/** @brief The PACK that a material slot names: "mtl_" and the slot's name, whatever the case of its letters (measured). */
static const tp::res::ResourcePack* FindMaterialPack(const tp::res::ResourcePack& MeshPack, const char* SlotName)
{
    const std::string Wanted = std::string("mtl_") + SlotName;

    for (const tp::res::ResourcePack::Depend& Needed : MeshPack.GetDepends())
    {
        const std::string Name = Needed.m_Name.GetText();

        if (Needed.m_Pack && _stricmp(Name.substr(Name.rfind('/') + 1).c_str(), Wanted.c_str()) == 0)
        {
            return Needed.m_Pack.Get();
        }
    }

    return nullptr;
}

template <typename T>
static const T* FindFirst(const tp::res::ResourcePack& Pack)
{
    for (const std::unique_ptr<tp::res::Resource>& Part : Pack.GetResources())
    {
        if (const T* Found = dynamic_cast<const T*>(Part.get()))
        {
            return Found;
        }
    }

    return nullptr;
}

void TitleSceneView::CollectItems(void)
{
    for (const MeshInstance& Instance : m_pScene->GetMeshes())
    {
        const tp::gx::ResMesh* Mesh = Instance.m_bVisible ? FindFirst<tp::gx::ResMesh>(*Instance.m_pMesh->m_Pack) : nullptr;

        if (Mesh != nullptr && Mesh->GetMeshHead() != nullptr)
        {
            AddMesh(Instance, *Mesh);
        }
    }

    capgras::Log("the title's scene: %zu parts", m_Items.size());
}

void TitleSceneView::AddMesh(const MeshInstance& Instance, const tp::gx::ResMesh& Mesh)
{
    const tpGxMeshHead& Head = *Mesh.GetMeshHead();

    for (const tpGxMeshHead::SubMesh& Part : Head.GetSubMeshes())
    {
        const uint32_t Bone = Head.GetShapes()[Part.m_Shape].m_Bone;
        const char* PartName = Bone < Head.m_BoneCount ? Head.GetBones()[Bone].m_Name.Get() : "";

        if (Instance.GetPart(PartName).m_bShown && !AddItem(*Instance.m_pMesh->m_Pack, Mesh, Part, Instance.m_World, nullptr))
        {
            capgras::Log("%s: the part %s cannot be drawn", Mesh.GetName(), PartName);
        }
    }
}

/** @brief The effect's file is not waited for: its meshes join the scene when they are there. */
void TitleSceneView::CollectEffects(void)
{
    for (const EffectModel& Model : m_pScene->GetEffectModels())
    {
        m_bEffectsCollected = true;
        const auto* Mesh = FindFirst<tp::gx::ResMesh>(*Model.m_pMeshPack);

        if (Mesh == nullptr || Mesh->GetMeshHead() == nullptr)
        {
            continue;
        }

        for (const tpGxMeshHead::SubMesh& Part : Mesh->GetMeshHead()->GetSubMeshes())
        {
            if (!AddItem(*Model.m_pMeshPack, *Mesh, Part, Model.m_World, &Model))
            {
                capgras::Log("%s: a part cannot be drawn", Mesh->GetName());
            }
        }
    }
}

bool TitleSceneView::AddItem(const tp::res::ResourcePack& MeshPack, const tp::gx::ResMesh& Mesh, const tpGxMeshHead::SubMesh& Part,
                             const tp::K_MATH::CMatrix& World, const EffectModel* Mover)
{
    const char* SlotName = Mesh.GetMeshHead()->GetMaterials()[Part.m_Material].m_Name.Get();
    const tp::res::ResourcePack* Pack = FindMaterialPack(MeshPack, SlotName);
    const auto* Asset = Pack != nullptr ? FindFirst<tp::res::ResXonAssetParam>(*Pack) : nullptr;
    const auto* Material = Asset != nullptr ? Asset->FindObject<tpGxMaterialInstanceV2>() : nullptr;

    DrawItem Item;
    Item.m_pShape = &Mesh.GetShapes()[Part.m_Shape];
    Item.m_FirstIndex = Part.m_FirstIndex;
    Item.m_IndexCount = Part.m_IndexCount;
    Item.m_pMover = Mover;

    if (Material == nullptr || !Item.m_pShape->m_Indices)
    {
        return false;
    }

    for (const VertexAttribute& Attribute : kVertexAttributes)
    {
        const tp::rhi::VertexBufferView* Stream = Item.m_pShape->Find(Attribute.m_Semantic);

        if (Stream == nullptr || Stream->GetStride() != Attribute.m_Stride)
        {
            return false;
        }
    }

    if (!DescribeMaterial(World, *Pack, *Material, Item))
    {
        return false;
    }

    m_Items.push_back(std::move(Item));

    return true;
}

static void CopyParameter(const tpGxMaterialInstanceV2& Material, const char* Name, float* Target, size_t Count)
{
    if (const float* Value = Material.FindParameter(Name))
    {
        std::copy_n(Value, Count, Target);
    }
}

/** @brief The constants and textures of a material. What it leaves out has the value of its master material (measured in the files). */
bool TitleSceneView::DescribeMaterial(const tp::K_MATH::CMatrix& World, const tp::res::ResourcePack& Pack,
                                      const tpGxMaterialInstanceV2& Material, DrawItem& Item)
{
    struct TextureSlot
    {
        uint32_t m_Register;
        const char* m_Name;
        const char* m_Default;
    };

    static constexpr TextureSlot kStandardSlots[] = {
        { MaterialRegister_BaseColor, "texBaseColor", "default.bc.rtex" },
        { MaterialRegister_Orm, "texORM", "default.orm.rtex" },
        { MaterialRegister_Normal, "texNormal", "default.n.rtex" },
        { MaterialRegister_Emissive, "texEmissive", "black.bc.rtex" },
    };
    static constexpr TextureSlot kWaterSlots[] = {
        { MaterialRegister_BaseColor, "texBaseColor", "default.bc.rtex" },
        { MaterialRegister_Orm, "texORM", "default.orm.rtex" },
        { MaterialRegister_Normal, "texNormal0", "default.n.rtex" },
        { MaterialRegister_SecondNormal, "texNormal1", "default.n.rtex" },
        { MaterialRegister_FoamColor, "texFoamColor", "black.bc.rtex" },
        { MaterialRegister_FoamMask, "texFoamMask", "black.bc.rtex" }, // the title's water sets it by an older name, so it has no foam
    };
    static constexpr TextureSlot kTransparentSlots[] = { { MaterialRegister_BaseColor, "texBaseColor", "default.bc.rtex" } };

    static constexpr const char* kWaterLayers[][3] = { { "gUVScale0", "gUVOffset0", "gUVRotate0" },
                                                       { "gUVScale1", "gUVOffset1", "gUVRotate1" },
                                                       { "gUVScale2", "gUVOffset2", "gUVRotate2" } };

    MaterialConstants Constants = {};
    Constants.m_World = World;
    Constants.m_EmissiveIntensity = 1.0f;
    std::fill(std::begin(Constants.m_ColorScale), std::end(Constants.m_ColorScale), 1.0f);

    for (float(&Layer)[4] : Constants.m_UvLayers)
    {
        Layer[0] = 1.0f;
        Layer[1] = 1.0f;
    }

    std::span<const TextureSlot> Slots = kStandardSlots;

    if (std::string(Material.m_Master.m_Text.Get()).ends_with("/master_rs_opaque_water"))
    {
        Item.m_Kind = Kind::Water;
        Slots = kWaterSlots;

        for (size_t Layer = 0; Layer < _countof(kWaterLayers); ++Layer)
        {
            CopyParameter(Material, kWaterLayers[Layer][0], &Constants.m_UvLayers[Layer][0], 2);
            CopyParameter(Material, kWaterLayers[Layer][1], &Constants.m_UvLayers[Layer][2], 2);
            CopyParameter(Material, kWaterLayers[Layer][2], &Constants.m_UvRotations[Layer], 1);
        }

        CopyParameter(Material, "gDistortion", &Constants.m_Distortion, 1);
    }
    else
    {
        if (Material.m_BlendMode.m_Value >= tp::gx::MaterialBlend::Transparent_maybe)
        {
            Item.m_Kind = Kind::Transparent;
            Slots = kTransparentSlots;
        }

        CopyParameter(Material, "gUVScale", &Constants.m_UvLayers[0][0], 2);
        CopyParameter(Material, "gUVSpeed", &Constants.m_UvLayers[0][2], 2);
        CopyParameter(Material, "gUVRotate", &Constants.m_UvRotations[0], 1);
        CopyParameter(Material, "gColorScale", Constants.m_ColorScale, 4);
        CopyParameter(Material, "gEmissiveIntensity", &Constants.m_EmissiveIntensity, 1);

        if (Material.m_BlendMode.m_Value == tp::gx::MaterialBlend::AlphaTest)
        {
            CopyParameter(Material, "gAlphaThreshold", &Constants.m_AlphaThreshold, 1);
        }
    }

    tp::rhi::Device& Device = GxRenderSystem::GetInstance().GetDevice();
    const bool IsMoving = Item.m_pMover != nullptr;
    Item.m_bTwoSided = Material.m_TwoSided.m_bIsSet != 0 && Material.m_TwoSided.m_Value != 0;

    tp::rhi::BufferDesc Desc;
    Desc.m_Size = sizeof(Constants);
    Desc.m_VersionCount = IsMoving ? kFramesInFlight : 1;
    Desc.m_pInitialData = IsMoving ? nullptr : &Constants;
    Item.m_Constants = Device.CreateBuffer(Desc);

    if (!Item.m_Constants)
    {
        return false;
    }

    for (uint32_t Slot = 0; Slot < kFramesInFlight; ++Slot)
    {
        const uint32_t Version = IsMoving ? Slot : 0;
        const RefPtr<tp::rhi::ConstantBufferView> View = Device.CreateConstantBufferView(*Item.m_Constants, Version);

        if (!View)
        {
            return false;
        }

        if (IsMoving)
        {
            memcpy(Item.m_Constants->GetMemory(Version), &Constants, sizeof(Constants));
        }

        Item.m_Descriptors[Slot] = CreateDescriptorSet();
        Item.m_Descriptors[Slot]->SetConstants(1, tp::rhi::StageMask_Vertex | tp::rhi::StageMask_Pixel, View);
    }

    for (const TextureSlot& Slot : Slots)
    {
        const tpGxMaterialInstanceV2::Texture* Chosen = Material.FindTexture(Slot.m_Name);
        const tp::fnd::HashTextPtr FileName = Chosen != nullptr ? Chosen->m_File.Get() : tp::fnd::HashTextPtr(Slot.m_Default);
        const auto* Texture = dynamic_cast<const tp::gx::ResTexture*>(Pack.Find(FileName));

        if (Texture == nullptr || !Texture->GetTextureView())
        {
            capgras::Log("%s: no texture %s", Pack.GetName().GetText(), FileName.GetText());
            return false;
        }

        for (const RefPtr<tp::rhi::DescriptorSet>& Descriptors : Item.m_Descriptors)
        {
            Descriptors->SetTexture(Slot.m_Register, tp::rhi::StageMask_Pixel, Texture->GetTextureView());
        }
    }

    return true;
}

// ---- The frame -----------------------------------------------------------------------------------------------------

static void SetVector(float (&Target)[3], const tp::K_MATH::CVector& Value)
{
    Target[0] = Value.m_X;
    Target[1] = Value.m_Y;
    Target[2] = Value.m_Z;
}

static void SetColor(float (&Target)[3], const float (&Color)[4], float Factor)
{
    for (size_t Channel = 0; Channel < _countof(Target); ++Channel)
    {
        Target[Channel] = std::pow(Color[Channel], kColorGamma) * Factor;
    }
}

/** @brief A light's range, or less where it has faded away before. 0x140893380, called for every light by 0x1408B84B0 (read). */
static float GetInverseSquaredRange(float Range, float ExposedIntensity)
{
    const float SquaredReach = ExposedIntensity / kCutOffLuminance;

    return 1.0f / std::max(std::min(Range * Range, SquaredReach), FLT_EPSILON);
}

/** @brief The camera, its mirror image under the water, and the lights. */
void TitleSceneView::WriteViewConstants(uint32_t FrameSlot, float Seconds)
{
    const CameraState& Camera = m_pScene->GetCamera();
    const LightState& Lights = m_pScene->GetLight();

    ViewConstants Constants = {};
    Constants.m_ViewProjection = Camera.GetProjection(static_cast<float>(m_Width) / static_cast<float>(m_Height)) * Camera.m_View;
    SetVector(Constants.m_Eye, Camera.m_Eye);
    Constants.m_Seconds = Seconds;
    Constants.m_ClipPlane[3] = 1.0f; // cuts nothing off
    Constants.m_WaterHeight = kWaterHeight;
    Constants.m_ReflectionIntensity = m_ReflectionIntensity;

    for (const PointLight& Source : Lights.m_PointLights)
    {
        if (Constants.m_LightCount < kMaxLights)
        {
            LightConstants& Light = Constants.m_Lights[Constants.m_LightCount++];
            SetVector(Light.m_Position, Source.m_Position);
            SetColor(Light.m_Color, Source.m_Color, Source.m_Intensity * m_Exposure * kPointLightFactor);
            Light.m_InverseSquaredRange = GetInverseSquaredRange(Source.m_Range, Source.m_Intensity * m_Exposure);
            Light.m_ConeOffset = 1.0f; // the same in all directions
        }
    }

    for (const SpotLight& Source : Lights.m_SpotLights)
    {
        if (Constants.m_LightCount < kMaxLights)
        {
            // Both angles are measured across the cone, so half of one is what lies between its axis and its edge. 0x1408B93DC to
            // 0x1408B9545 (read).
            const float OuterCosine = std::cos(Source.m_OuterAngle / 2.0f);
            const float InnerCosine = std::cos(Source.m_InnerAngle / 2.0f);

            LightConstants& Light = Constants.m_Lights[Constants.m_LightCount++];
            SetVector(Light.m_Position, Source.m_Position);
            SetVector(Light.m_Direction, Source.m_Direction);
            SetColor(Light.m_Color, Source.m_Color, Source.m_Intensity * m_Exposure * kSpotLightFactor);
            Light.m_InverseSquaredRange = GetInverseSquaredRange(Source.m_Range, Source.m_Intensity * m_Exposure);
            Light.m_ConeScale = 1.0f / std::max(InnerCosine - OuterCosine, FLT_EPSILON);
            Light.m_ConeOffset = -OuterCosine * Light.m_ConeScale;
        }
    }

    memcpy(m_ViewConstants[static_cast<size_t>(View::Main)]->GetMemory(FrameSlot), &Constants, sizeof(Constants));

    // The scene upside down in front of the same camera. What shines in it, shines towards the camera's own mirror image.
    tp::K_MATH::CMatrix Mirror;
    Mirror.m_Rows[1][1] = -1.0f;
    Mirror.m_Rows[1][tp::K_MATH::kTranslationColumn] = 2.0f * kWaterHeight;

    Constants.m_ViewProjection = Constants.m_ViewProjection * Mirror;
    Constants.m_Eye[1] = 2.0f * kWaterHeight - Constants.m_Eye[1];
    Constants.m_ClipPlane[1] = 1.0f;
    Constants.m_ClipPlane[3] = kMirrorOverlap - kWaterHeight;
    memcpy(m_ViewConstants[static_cast<size_t>(View::Mirror)]->GetMemory(FrameSlot), &Constants, sizeof(Constants));
}

void TitleSceneView::MoveItems(uint32_t FrameSlot)
{
    static_assert(offsetof(MaterialConstants, m_World) == 0);

    for (const DrawItem& Item : m_Items)
    {
        if (Item.m_pMover != nullptr)
        {
            memcpy(Item.m_Constants->GetMemory(FrameSlot), &Item.m_pMover->m_World, sizeof(Item.m_pMover->m_World));
        }
    }
}

void TitleSceneView::DrawItems(tp::rhi::CommandList& Commands, View From, Kind Wanted, uint32_t FrameSlot)
{
    for (const DrawItem& Item : m_Items)
    {
        if (Item.m_Kind != Wanted || (Item.m_pMover != nullptr && !Item.m_pMover->m_bVisible))
        {
            continue;
        }

        Commands.SetPipelineState(*m_Pipelines[static_cast<size_t>(From)][static_cast<size_t>(Wanted)][Item.m_bTwoSided]);
        Commands.SetDescriptorSet(*Item.m_Descriptors[FrameSlot]);

        for (uint32_t Slot = 0; Slot < _countof(kVertexAttributes); ++Slot)
        {
            Commands.SetVertexBuffer(*Item.m_pShape->Find(kVertexAttributes[Slot].m_Semantic), Slot);
        }

        Commands.SetIndexBuffer(*Item.m_pShape->m_Indices);
        Commands.DrawIndexed(Item.m_IndexCount, Item.m_FirstIndex);
    }
}

void TitleSceneView::DrawScene(tp::rhi::CommandList& Commands, View From, uint32_t FrameSlot)
{
    static constexpr float kBlack[4] = { 0.0f, 0.0f, 0.0f, 1.0f }; // the title has no sky (docs/title_scene.md)

    const tp::rhi::DrawLump& Lump = *m_Targets[static_cast<size_t>(From)].m_Lump;

    Commands.BeginEvent(From == View::Mirror ? L"Mirror" : L"Scene");
    Commands.ClearTarget(Lump, kBlack);
    Commands.ClearDepth(Lump, kFarDepth);
    Commands.BeginRenderPass(Lump);
    Commands.SetDescriptorSet(*m_ViewDescriptors[static_cast<size_t>(From)][FrameSlot]);

    DrawItems(Commands, From, Kind::Standard, FrameSlot);

    if (From == View::Main)
    {
        DrawItems(Commands, From, Kind::Water, FrameSlot);
    }

    DrawItems(Commands, From, Kind::Transparent, FrameSlot);
    Commands.EndRenderPass();
    Commands.EndEvent();
}

void TitleSceneView::DrawScreen(tp::rhi::CommandList& Commands, const wchar_t* Name, const tp::rhi::DrawLump& Lump,
                                const tp::rhi::PipelineState& Pipeline, const tp::rhi::DescriptorSet& Descriptors)
{
    Commands.BeginEvent(Name);
    Commands.BeginRenderPass(Lump);
    Commands.SetPipelineState(Pipeline);
    Commands.SetDescriptorSet(Descriptors);
    Commands.Draw(kFullScreenVertices);
    Commands.EndRenderPass();
    Commands.EndEvent();
}

void TitleSceneView::Record(tp::rhi::CommandList& Commands, float Seconds, uint32_t Width, uint32_t Height)
{
    const auto IsVisible = [](const MeshInstance& Instance) { return Instance.m_bVisible; };

    if (m_pScene == nullptr || Width == 0 || Height == 0 ||
        !std::any_of(m_pScene->GetMeshes().begin(), m_pScene->GetMeshes().end(), IsVisible))
    {
        return;
    }

    // Neither the settings nor which parts are shown change any more.
    if (!m_bCollected)
    {
        if (!ReadSettings())
        {
            capgras::Log("the title's scene has no settings or shaders for its picture");
            Finalize();

            return;
        }

        CollectItems();
        m_bCollected = true;
    }

    if (!m_bEffectsCollected)
    {
        CollectEffects();
    }

    if ((m_Width != Width || m_Height != Height) && !CreateTargets(Width, Height))
    {
        capgras::Log("the title's scene has no targets of %u x %u", Width, Height);
        Finalize();

        return;
    }

    const uint32_t FrameSlot = m_Frame++ % kFramesInFlight;
    const D3D11_VIEWPORT Viewport = { 0.0f, 0.0f, static_cast<float>(Width), static_cast<float>(Height), 0.0f, 1.0f };

    WriteViewConstants(FrameSlot, Seconds);
    MoveItems(FrameSlot);
    Commands.SetViewports({ &Viewport, 1 });
    DrawScene(Commands, View::Mirror, FrameSlot);
    DrawScene(Commands, View::Main, FrameSlot);

    DrawScreen(Commands, L"Resolve", *m_Resolved.m_Lump, *m_ResolvePipeline, *m_ResolveDescriptors);
    m_Bloom.Record(Commands);
    Commands.SetViewports({ &Viewport, 1 });
    DrawScreen(Commands, L"Picture", GxRenderSystem::GetInstance().GetBackBufferTargets(), *m_PicturePipeline, *m_PictureDescriptors);
}
