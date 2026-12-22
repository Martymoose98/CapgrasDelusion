#include "libtp/gx/SceneMesh.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <numeric>
#include <string>
#include <tuple>

#include "capgras/Log.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/ResTexture.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/rs/SystemBuffers.h"

namespace tp::gx
{

static constexpr const char* kFurMaster = "rs_fur"; // in 0x1407D76D0 (read)

/** @brief Where a mesh is, now and in the last frame, and its place in the lightmap. The names are the shaders'. */
struct SystemCbMesh
{
    rs::Matrix3x4 m_World;
    rs::Matrix3x4 m_PreviousWorld;
    float m_LightmapUvLinearTransform[4] = { 1.0f, 0.0f, 0.0f, 1.0f };
    float m_LightmapUvTranslation[2] = {};
    float m_Padding[2] = {};
};

static_assert(sizeof(SystemCbMesh) == 128);

/** @brief One place of an instanced mesh, as the shaders read it (its stride in their code). */
struct InstanceTransform
{
    rs::Matrix3x4 m_World;
    rs::Matrix3x4 m_PreviousWorld;
};

static_assert(sizeof(InstanceTransform) == 96);

/** @brief The mesh among a PACK's files; of several the first, which is the most detailed (docs/formats/levels.md). */
static const ResMesh* FindMesh(const res::ResourcePack& Pack)
{
    for (const std::unique_ptr<res::Resource>& File : Pack.GetResources())
    {
        const auto* Mesh = dynamic_cast<const ResMesh*>(File.get());

        if (Mesh != nullptr && Mesh->GetMeshHead() != nullptr && strstr(Mesh->GetName(), ".lod") == nullptr)
        {
            return Mesh;
        }
    }

    return nullptr;
}

/** @brief The material PACK for a slot: the slot has its name without the folder and "mtl_". */
static const IAssetMaterialV2* FindMaterial(const res::ResourcePack& MeshPack, const char* SlotName)
{
    const std::string Wanted = std::string("mtl_") + SlotName;

    for (const res::ResourcePack::Depend& Needed : MeshPack.GetDepends())
    {
        const std::string Name = Needed.m_Name.GetText();

        if (Needed.m_Pack && _stricmp(Name.substr(Name.rfind('/') + 1).c_str(), Wanted.c_str()) == 0)
        {
            return Needed.m_Pack->GetAsset<AssetMaterialInstanceV2>();
        }
    }

    return nullptr;
}

template <typename T>
static rhi::RefPtr<rhi::ConstantBufferView> CreateConstants(rhi::Device& Device, const T* Values, uint32_t Size)
{
    const rhi::RefPtr<rhi::Buffer> Buffer = Device.CreateBuffer({ rhi::BufferFlag_Constant, Size, 1, Values });

    return Buffer ? Device.CreateConstantBufferView(*Buffer, 0) : rhi::RefPtr<rhi::ConstantBufferView>();
}

template <typename T>
static rhi::RefPtr<rhi::BufferView> CreateElements(rhi::Device& Device, const std::vector<T>& Values)
{
    const uint32_t Size = static_cast<uint32_t>(Values.size() * sizeof(T));
    const rhi::RefPtr<rhi::Buffer> Buffer = Device.CreateBuffer({ rhi::BufferFlag_ShaderResource, Size, 1, Values.data(), sizeof(T) });

    return Buffer ? Device.CreateBufferView(*Buffer) : rhi::RefPtr<rhi::BufferView>();
}

void SceneMesh::SetBox(std::span<const K_MATH::CMatrix> Worlds) noexcept
{
    const tpGxMeshHead& Head = GetHead();
    const K_MATH::BoundingBox Box = { { Head.m_BoxMin[0], Head.m_BoxMin[1], Head.m_BoxMin[2] },
                                      { Head.m_BoxMax[0], Head.m_BoxMax[1], Head.m_BoxMax[2] } };

    m_WorldBox = {};

    for (const K_MATH::CMatrix& World : Worlds)
    {
        m_WorldBox.Add(K_MATH::MakeBox(Box.GetCorners(), World));
    }

    m_Place = m_Kind == Kind::Moving ? (m_WorldBox.m_Min + m_WorldBox.m_Max) * 0.5f : Worlds.front().GetColumn(K_MATH::kTranslationColumn);

}

bool SceneMesh::CreatePlaces(rhi::Device& Device, const K_MATH::CMatrix& World)
{
    m_WorldConstants = Device.CreateBuffer({ rhi::BufferFlag_Constant, sizeof(SystemCbMesh), kWorldCount });

    if (!m_WorldConstants)
    {
        return false;
    }

    for (uint32_t Index = 0; Index < kWorldCount; ++Index)
    {
        m_WorldViews[Index] = Device.CreateConstantBufferView(*m_WorldConstants, Index);
    }

    m_World = World;
    SetWorld(World);

    return true;
}

void SceneMesh::SetWorld(const K_MATH::CMatrix& World)
{
    SystemCbMesh Constants;
    Constants.m_World = rs::Matrix3x4(World);
    Constants.m_PreviousWorld = rs::Matrix3x4(m_World);

    m_CurrentWorld = (m_CurrentWorld + 1) % kWorldCount;
    memcpy(m_WorldConstants->GetMemory(m_CurrentWorld), &Constants, sizeof(Constants));
    m_World = World;
    SetBox({ &World, 1 });
}

void SceneMesh::SetPartVisibility(const std::function<PartVisibility(const char* PartName)>& Choose)
{
    for (Part& One : m_Parts)
    {
        One.m_Visibility = Choose(One.m_Name);
    }
}

bool SceneMesh::CreateWorld(rhi::Device& Device, std::span<const K_MATH::CMatrix> Worlds)
{
    m_InstanceCount = static_cast<uint32_t>(Worlds.size());
    SetBox(Worlds);

    if (m_Kind == Kind::Placed)
    {
        return CreatePlaces(Device, Worlds.front());
    }

    if (m_Kind != Kind::Instanced)
    {
        SystemCbMesh Constants;
        Constants.m_World = rs::Matrix3x4(Worlds.front());
        Constants.m_PreviousWorld = Constants.m_World;

        if (!m_LightmapUvs.empty())
        {
            const auto Translation = m_LightmapUvTransform.begin() + std::size(Constants.m_LightmapUvLinearTransform);
            std::copy(m_LightmapUvTransform.begin(), Translation, Constants.m_LightmapUvLinearTransform);
            std::copy(Translation, m_LightmapUvTransform.end(), Constants.m_LightmapUvTranslation);
        }

        m_MeshConstants = CreateConstants(Device, &Constants, sizeof(Constants));

        return static_cast<bool>(m_MeshConstants);
    }

    // Retail sorts the places in sight to the front of the index list; ours draws all.
    std::vector<InstanceTransform> Transforms;
    std::vector<uint32_t> Indices(Worlds.size());
    std::iota(Indices.begin(), Indices.end(), 0);

    for (const K_MATH::CMatrix& World : Worlds)
    {
        Transforms.push_back({ rs::Matrix3x4(World), rs::Matrix3x4(World) });
    }

    m_InstanceTransforms = CreateElements(Device, Transforms);
    m_InstanceIndices = CreateElements(Device, Indices);

    return m_InstanceTransforms && m_InstanceIndices;
}

bool SceneMesh::CreateBones(rhi::Device& Device)
{
    static constexpr SkinMatrix kIdentity = { { { 1.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f, 0.0f } } };

    const size_t BoneCount = GetHead().GetSkinBones().size();
    m_Bones.resize(BoneCount == 0 ? 0 : m_Kind == Kind::Moving ? kBoneBufferCount : 1);

    for (BoneBuffer& Bones : m_Bones)
    {
        const uint32_t Size = static_cast<uint32_t>(BoneCount * sizeof(SkinMatrix));
        Bones.m_Buffer = Device.CreateBuffer({ rhi::BufferFlag_ShaderResource, Size, 1, nullptr, sizeof(SkinMatrix) });

        if (!Bones.m_Buffer)
        {
            return false;
        }

        std::fill_n(reinterpret_cast<SkinMatrix*>(Bones.m_Buffer->GetMemory(0)), BoneCount, kIdentity);
        Bones.m_View = Device.CreateBufferView(*Bones.m_Buffer);
    }

    return true;
}

void SceneMesh::UpdateBones(IMotionBinder& Binder)
{
    if (m_Kind != Kind::Moving || m_Bones.empty())
    {
        return;
    }

    const std::span<const tpGxMeshHead::SkinBone> Records = GetHead().GetSkinBones();
    m_CurrentBones = (m_CurrentBones + 1) % static_cast<uint32_t>(m_Bones.size());
    auto* Matrices = reinterpret_cast<SkinMatrix*>(m_Bones[m_CurrentBones].m_Buffer->GetMemory(0));
    Binder.Update({ Matrices, Records.size() });

    // Round the bones with the radius that each record has. Inferred: what retail makes this box of is not read.
    m_WorldBox = K_MATH::BoundingBox();

    for (size_t Index = 0; Index < Records.size(); ++Index)
    {
        K_MATH::CMatrix ToWorld;
        K_MATH::CMatrix ToBone;
        memcpy(ToWorld.m_Rows, Matrices[Index].m_Rows, sizeof(Matrices[Index].m_Rows));
        memcpy(ToBone.m_Rows, Records[Index].m_InverseRestMatrix, sizeof(ToBone.m_Rows));

        const float Radius = Records[Index].m_Radius;
        const K_MATH::CVector Place = K_MATH::Transform(ToWorld, K_MATH::Inverse(ToBone).GetColumn(K_MATH::kTranslationColumn));
        m_WorldBox.Add(Place - K_MATH::CVector{ Radius, Radius, Radius });
        m_WorldBox.Add(Place + K_MATH::CVector{ Radius, Radius, Radius });
    }
}

SceneMesh::MaterialParameters SceneMesh::CreateParameters(rhi::Device& Device, const IAssetMaterialV2& Material) const
{
    MaterialParameters Result;
    Result.m_pMaterial = &Material;
    const std::span<const tpGxMaterialV2::ConstantBuffer> Buffers = Material.GetConstantBuffers();

    for (size_t Index = 0; Index < Buffers.size(); ++Index)
    {
        std::vector<uint8_t> Values(Buffers[Index].m_Size);
        Material.FillConstants(Index, Values.data());
        Result.m_Constants.push_back(CreateConstants(Device, Values.data(), Buffers[Index].m_Size));
    }

    return Result;
}

std::unique_ptr<SceneMesh::PassMaterial> SceneMesh::CreatePass(rhi::Device& Device, const MaterialParameters& Source,
                                                               const MaterialPipelineInitializerBase& Pass,
                                                               const MeshVariation& Variation) const
{
    auto Result = std::make_unique<PassMaterial>();
    Result->m_pMaterial = Source.m_pMaterial;
    Result->m_Pipeline = Pass.Create(Device, *Source.m_pMaterial, Variation);

    if (Result->m_Pipeline == nullptr)
    {
        return nullptr;
    }

    const std::span<const tpGxMaterialV2::ConstantBuffer> Buffers = Source.m_pMaterial->GetConstantBuffers();
    const std::span<const tpGxMaterialInstanceV2::Texture> Slots = Source.m_pMaterial->GetTextureSlots();
    const rhi::RefPtr<rhi::Sampler>& Sampler = GxCentral::GetInstance().GetSampler(Pass.GetSampler());

    // What the material brings is the same in every frame; the scene's constants are set when it is drawn.
    for (rhi::RefPtr<rhi::DescriptorSet>& Set : Result->m_Descriptors)
    {
        Set = rhi::RefPtr<rhi::DescriptorSet>::Adopt(new rhi::DescriptorSet(Result->m_Pipeline->m_Layout));

        // Nothing for what nobody sets, or the last draw's textures would stay. Probes and lightmaps are not built yet.
        for (const rhi::DescriptorSetLayout::Element& Known : Result->m_Pipeline->m_Layout->GetElements())
        {
            if (Known.m_Type == rhi::DescriptorType::ShaderResource)
            {
                Set->SetTexture(Known.m_Name.c_str(), {});
            }
            else if (Known.m_Type == rhi::DescriptorType::Sampler)
            {
                Set->SetSampler(Known.m_Name.c_str(), Sampler);
            }
        }

        for (size_t Index = 0; Index < Buffers.size(); ++Index)
        {
            Set->SetConstants(Buffers[Index].m_Name.m_Text.Get(), Source.m_Constants[Index]);
        }

        for (size_t Index = 0; Index < Slots.size(); ++Index)
        {
            const ResTexture* Texture = Source.m_pMaterial->GetTexture(Index);

            if (Texture != nullptr)
            {
                Set->SetTexture(Slots[Index].m_Register.m_Text.Get(), Texture->GetTextureView(), Sampler);
            }
        }

        if (m_Kind == Kind::Instanced)
        {
            Set->SetTexture("SystemBuffInstanceTrans", m_InstanceTransforms);
            Set->SetTexture("SystemBuffInstanceIndex", m_InstanceIndices);
        }
        else
        {
            Set->SetConstants("SystemCbMesh", m_MeshConstants);
        }
    }

    return Result;
}

bool SceneMesh::Initialize(rhi::Device& Device, const res::ResourcePack& MeshPack, std::span<const K_MATH::CMatrix> Worlds,
                           Kind MeshKind, const MeshLightmap* Lightmap)
{
    static constexpr uint32_t kFullPrecisionUvBit = 0x100;
    static constexpr VariantOverride kInstancing[] = { { "TPSVAR_ENABLE_INSTANCING", 1 } };
    static constexpr VariantOverride kLightmap[] = { { "TPSVAR_ENABLE_LIGHTMAP", 1 } }; // in 0x140046390

    m_pMesh = FindMesh(MeshPack);
    m_Kind = MeshKind;

    if (m_pMesh == nullptr || Worlds.empty() || (Lightmap != nullptr && !CreateLightmapUvs(Device, *Lightmap)) ||
        !CreateWorld(Device, Worlds) || !CreateBones(Device))
    {
        return false;
    }

    const tpGxMeshHead& Head = GetHead();

    for (const tpGxMeshHead::MaterialSlot& Slot : Head.GetMaterials())
    {
        const IAssetMaterialV2* Material = FindMaterial(MeshPack, Slot.m_Name.Get());
        m_Materials.push_back(Material != nullptr ? CreateParameters(Device, *Material) : MaterialParameters());

        if (Material == nullptr)
        {
            capgras::Log("%s: no material for %s", MeshPack.GetName().GetText(), Slot.m_Name.Get());
        }
    }

    // The same material needs another pipeline for vertices with another number of bones.
    std::map<std::tuple<uint32_t, uint32_t, uint32_t>, const PassMaterial*> Known;
    const std::span<const MaterialPipelineInitializerBase* const> Passes = GetMaterialPasses();

    for (const tpGxMeshHead::SubMesh& Source : Head.GetSubMeshes())
    {
        const tpGxMeshHead::Shape& Shape = Head.GetShapes()[Source.m_Shape];
        const MaterialParameters& Material = m_Materials[Source.m_Material];
        Part New;
        New.m_Name = Shape.m_Bone < Head.m_BoneCount ? Head.GetBones()[Shape.m_Bone].m_Name.Get() : "";
        New.m_pShape = &m_pMesh->GetShapes()[Source.m_Shape];
        New.m_FirstIndex = Source.m_FirstIndex;
        New.m_IndexCount = Source.m_IndexCount;

        if (Material.m_pMaterial == nullptr || !New.m_pShape->m_Indices)
        {
            continue;
        }

        const MaterialFlags Flags = Material.m_pMaterial->GetFlags();
        const bool IsTransparent = Flags.m_Blend >= MaterialBlend::Transparent_maybe;
        m_Traits.m_bHasSolid |= !IsTransparent;
        m_Traits.m_bIsTransparent |= IsTransparent;
        m_Traits.m_bDistorts |= Flags.m_bDistortion != 0;
        m_Traits.m_bWritesDepth |= Flags.m_bWritesDepth != 0;
        m_Traits.m_bHasFur |= strcmp(Material.m_pMaterial->GetMasterName(), kFurMaster) == 0;

        MeshVariation Variation;

        if (m_Kind == Kind::Instanced)
        {
            Variation.m_Overrides = kInstancing;
        }
        else if (!m_LightmapUvs.empty())
        {
            New.m_LightmapUvs = m_LightmapUvs[Source.m_Shape];
            Variation.m_Overrides = kLightmap;
        }

        Variation.m_InfluencesPerVertex = Shape.m_InfluencesPerVertex;
        Variation.m_bFullPrecisionUv = (Head.m_Flags & kFullPrecisionUvBit) != 0;

        for (uint32_t Pass = 0; Pass < Passes.size(); ++Pass)
        {
            const auto [Place, IsNew] = Known.insert({ { Source.m_Material, Shape.m_InfluencesPerVertex, Pass }, nullptr });

            if (IsNew)
            {
                if (std::unique_ptr<PassMaterial> Made = CreatePass(Device, Material, *Passes[Pass], Variation))
                {
                    Place->second = Made.get();
                    m_PassMaterials.push_back(std::move(Made));
                }
            }

            New.m_Passes.push_back(Place->second);
        }

        m_Parts.push_back(std::move(New));
    }

    return !m_Parts.empty();
}

size_t SceneMesh::GetPartCount(uint32_t Pass) const noexcept
{
    return static_cast<size_t>(
        std::count_if(m_Parts.begin(), m_Parts.end(), [Pass](const Part& One) { return One.m_Passes[Pass] != nullptr; }));
}

bool SceneMesh::CreateLightmapUvs(rhi::Device& Device, const MeshLightmap& Lightmap)
{
    const std::span<const tpGxMeshHead::Shape> Shapes = GetHead().GetShapes();
    const auto IsSame = [](const tpGxMeshHead::Shape& Shape, uint32_t Size) { return Shape.m_VertexCount == Size; };

    // Retail compares the number of all vertices, for each level of detail (0x140046390, read). A mesh that does not fit gets the probes.
    if (!std::equal(Shapes.begin(), Shapes.end(), Lightmap.m_ShapeSizes.begin(), Lightmap.m_ShapeSizes.end(), IsSame))
    {
        capgras::Log("%s does not fit its lightmap", m_pMesh->GetName());
        return true;
    }

    const uint8_t* Uvs = Lightmap.m_pUvs;

    for (const tpGxMeshHead::Shape& Shape : Shapes)
    {
        const uint32_t Size = Shape.m_VertexCount * MeshLightmap::kUvStride;
        const rhi::RefPtr<rhi::Buffer> Buffer = Device.CreateBuffer({ rhi::BufferFlag_Vertex, Size, 1, Uvs });

        if (!Buffer)
        {
            return false;
        }

        m_LightmapUvs.push_back(Device.CreateVertexBufferView(*Buffer, 0, MeshLightmap::kUvStride));
        Uvs += Size;
    }

    m_LightmapId = Lightmap.m_Id;
    m_LightmapUvTransform = Lightmap.m_UvTransform;

    return true;
}

const rhi::VertexBufferView* SceneMesh::FindStream(const Part& Owner, const VertexStream& Stream) noexcept
{
    return Stream.m_Semantic == MeshSemantic::LightmapUv ? Owner.m_LightmapUvs.Get()
                                                         : Owner.m_pShape->Find(Stream.m_Semantic, Stream.m_SemanticIndex);
}

void SceneMesh::SetIndirectLight(rhi::DescriptorSet& Set, const IndirectLight& Light) const
{
    using PassSampler = MaterialPipelineInitializerBase::PassSampler;

    static constexpr const char* kProbeNames[] = { "texProbeCoeffR", "texProbeCoeffG", "texProbeCoeffB" };

    const GxCentral& Central = GxCentral::GetInstance();
    const rhi::RefPtr<rhi::Sampler>& Smooth = Central.GetSampler(PassSampler::LinearClamp);

    if (!m_LightmapUvs.empty())
    {
        rhi::RefPtr<rhi::TextureView> Irradiance;
        rhi::RefPtr<rhi::TextureView> Direction;
        const bool HasLight = Light.m_pLightmaps != nullptr && Light.m_pLightmaps->Find(m_LightmapId, Irradiance, Direction);
        Set.SetTexture("texIrradiance", HasLight ? Irradiance : Light.m_Black, Smooth);
        Set.SetTexture("texDirection", HasLight ? Direction : Light.m_Black, Smooth);
        return;
    }

    Set.SetTexture("texProbeIndirection", Light.m_ProbeIndirection, Central.GetSampler(PassSampler::PointClamp));

    for (size_t Index = 0; Index < std::size(kProbeNames); ++Index)
    {
        Set.SetTexture(kProbeNames[Index], Light.m_ProbeCoefficients[Index], Smooth);
    }
}

void SceneMesh::Draw(rhi::CommandList& Commands, const MeshPassContext& Context) const
{
    const auto Hold = [](const rhi::ConstantBufferView* View)
    {
        if (View != nullptr)
        {
            const_cast<rhi::ConstantBufferView*>(View)->AddRef();
        }

        return rhi::RefPtr<rhi::ConstantBufferView>::Adopt(const_cast<rhi::ConstantBufferView*>(View));
    };

    for (const Part& One : m_Parts)
    {
        const PassMaterial* Material = One.m_Passes[Context.m_Pass];
        const bool IsThere = Context.m_bIsShadowMap ? One.m_Visibility.m_bCastsShadow : One.m_Visibility.m_bShown;

        if (Material == nullptr || !IsThere)
        {
            continue;
        }

        const ScenePassPipeline& Pipeline = *Material->m_Pipeline;
        const auto HasStream = [&One](const VertexStream& Stream) { return FindStream(One, Stream) != nullptr; };

        // Retail binds nothing for a stream the shape does not have; ours leaves the part out, so that it is noticed.
        if (!std::all_of(Pipeline.m_Streams.begin(), Pipeline.m_Streams.end(), HasStream))
        {
            continue;
        }

        rhi::DescriptorSet& Set = *Material->m_Descriptors[Context.m_FrameSlot];
        Set.SetConstants("SystemCbScene", Hold(Context.m_pScene));
        Set.SetConstants("SystemCbLightProbe", Hold(Context.m_pLightProbe));
        Set.SetConstants("SystemCbShadowGenerate", Hold(Context.m_pShadow));
        Set.SetConstants("SystemCbRimLight", Hold(Context.m_pRimLight));

        if (Context.m_pIndirectLight != nullptr)
        {
            SetIndirectLight(Set, *Context.m_pIndirectLight);
        }

        if (Context.m_pBindings != nullptr)
        {
            Context.m_pBindings->Apply(Set, Material->m_pMaterial->GetMasterName());
        }

        if (m_Kind == Kind::Placed)
        {
            Set.SetConstants("SystemCbMesh", m_WorldViews[m_CurrentWorld]);
        }

        if (!m_Bones.empty())
        {
            const uint32_t Count = static_cast<uint32_t>(m_Bones.size());
            Set.SetTexture("SystemBuffBones", m_Bones[m_CurrentBones].m_View);
            Set.SetTexture("SystemBuffPrevBones", m_Bones[(m_CurrentBones + Count - 1) % Count].m_View);
        }

        Commands.SetPipelineState(*Pipeline.m_State);
        Commands.SetDescriptorSet(Set);

        for (uint32_t Slot = 0; Slot < Pipeline.m_Streams.size(); ++Slot)
        {
            Commands.SetVertexBuffer(*FindStream(One, Pipeline.m_Streams[Slot]), Slot);
        }

        Commands.SetIndexBuffer(*One.m_pShape->m_Indices);
        Commands.DrawIndexed(One.m_IndexCount, One.m_FirstIndex, 0, m_InstanceCount);
    }
}

} // namespace tp::gx
