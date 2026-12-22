#include "libtp/gx/SceneMesh.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <map>
#include <string>
#include <tuple>

#include "capgras/Log.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/MeshAsset.h"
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

    m_Box = K_MATH::MakeOrientedBox(Box, Worlds.front());
    m_WorldBox = {};
    m_Places.clear();

    for (const K_MATH::CMatrix& World : Worlds)
    {
        m_WorldBox.Add(K_MATH::MakeBox(Box.GetCorners(), World));

        if (m_Kind == Kind::Instanced)
        {
            m_Places.push_back({ K_MATH::MakeOrientedBox(Box, World) });
        }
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
    WriteOwnConstants();
}

void SceneMesh::WriteOwnConstants(void) noexcept
{
    if (!m_bHasOwnValues)
    {
        return;
    }

    for (Level& One : m_Levels)
    {
        for (MaterialParameters& Material : One.m_Materials)
        {
            for (OwnConstants& Own : Material.m_OwnConstants)
            {
                memcpy(Own.m_Buffer->GetMemory(m_CurrentWorld), Own.m_Values.data(), Own.m_Values.size());
            }
        }
    }
}

void SceneMesh::ResetMaterialValues(void)
{
    for (Level& One : m_Levels)
    {
        for (MaterialParameters& Material : One.m_Materials)
        {
            for (size_t Index = 0; Index < Material.m_OwnConstants.size(); ++Index)
            {
                Material.m_pMaterial->FillConstants(Index, Material.m_OwnConstants[Index].m_Values.data());
            }
        }
    }
}

template <typename Change>
void SceneMesh::ChangeConstant(const char* Name, const char* MaterialName, const Change& Apply)
{
    const uint32_t Hash = fnd::HashTextPtr(Name).GetHash();

    for (Level& One : m_Levels)
    {
        const std::span<const tpGxMeshHead::MaterialSlot> Slots = One.m_pMesh->GetMeshHead()->GetMaterials();

        for (size_t Slot = 0; Slot < One.m_Materials.size(); ++Slot)
        {
            MaterialParameters& Material = One.m_Materials[Slot];

            if (MaterialName != nullptr && strcmp(Slots[Slot].m_Name.Get(), MaterialName) != 0)
            {
                continue;
            }

            for (size_t Index = 0; Index < Material.m_OwnConstants.size(); ++Index)
            {
                OwnConstants& Own = Material.m_OwnConstants[Index];
                const tpGxMaterialV2::Parameter* const Found = Material.m_pMaterial->GetConstantBuffers()[Index].Find(Hash);

                if (Found != nullptr && Own.m_Buffer && Found->m_Offset < Own.m_Values.size())
                {
                    const size_t Size = std::min(Found->m_Count * sizeof(float), Own.m_Values.size() - Found->m_Offset);
                    Apply(*Material.m_pMaterial, Index, *Found, std::span(Own.m_Values).subspan(Found->m_Offset, Size));
                }
            }
        }
    }
}

void SceneMesh::SetMaterialValue(const char* Name, std::span<const float> Values, const char* MaterialName) noexcept
{
    ChangeConstant(Name, MaterialName,
                   [this, Values](const IAssetMaterialV2&, size_t, const tpGxMaterialV2::Parameter&, std::span<uint8_t> Target)
                   {
                       memcpy(Target.data(), Values.data(), std::min(Values.size_bytes(), Target.size()));
                       m_bHasOwnValues = true;
                   });
}

void SceneMesh::ResetMaterialValue(const char* Name, const char* MaterialName)
{
    std::vector<uint8_t> Whole;

    ChangeConstant(Name, MaterialName,
                   [&Whole](const IAssetMaterialV2& Material, size_t Index, const tpGxMaterialV2::Parameter& Known, std::span<uint8_t> Target)
                   {
                       Whole.resize(Material.GetConstantBuffers()[Index].m_Size);
                       Material.FillConstants(Index, Whole.data());
                       memcpy(Target.data(), Whole.data() + Known.m_Offset, Target.size());
                   });
}

void SceneMesh::SetPartVisibility(const std::function<PartVisibility(const char* PartName)>& Choose)
{
    for (Level& Detail : m_Levels)
    {
        for (Part& One : Detail.m_Parts)
        {
            One.m_Visibility = Choose(One.m_Name);
        }
    }
}

void SceneMesh::SetClipBoxes(std::span<const K_MATH::OrientedBox> Boxes, uint32_t Version) noexcept
{
    const bool CanMove = m_Kind == Kind::Placed || m_Kind == Kind::Moving;

    if (Version == m_ClipVersion && !CanMove)
    {
        return;
    }

    m_ClipVersion = Version;

    const auto IsIn = [Boxes](const K_MATH::OrientedBox& Box)
    { return std::any_of(Boxes.begin(), Boxes.end(), [&Box](const K_MATH::OrientedBox& Clip) { return Clip.Encloses(Box); }); };

    for (Place& One : m_Places)
    {
        One.m_bIsClipped = IsIn(One.m_Box);
    }

    m_bIsClipped = m_Places.empty() && IsIn(m_Box);
}

void SceneMesh::Cull(rhi::Device& Device, const CullView& View, uint32_t FrameSlot)
{
    if (m_Kind == Kind::Instanced)
    {
        CullPlaces(Device, View, FrameSlot);
        return;
    }

    const uint32_t Bit = 1u << View.m_Index;
    const K_MATH::OrientedBox Box = K_MATH::ToView(View.m_View, m_Box);

    if (!View.CanSee(Box, m_LeastSize))
    {
        m_HiddenViews |= Bit;
        return;
    }

    m_HiddenViews &= ~Bit;

    if (View.m_Index == SceneView::kCamera)
    {
        m_CurrentLevel = View.SelectLevel(Box, m_LevelSizes);
    }

    if (!m_bHasPartBoxes)
    {
        return;
    }

    for (Part& One : m_Levels[m_CurrentLevel].m_Parts)
    {
        const bool CanSeePart = View.CanSee(K_MATH::ToView(View.m_View, One.m_Box), 0.0f);
        One.m_HiddenViews = CanSeePart ? One.m_HiddenViews & ~Bit : One.m_HiddenViews | Bit;
    }
}

void SceneMesh::CullPlaces(rhi::Device& Device, const CullView& View, uint32_t FrameSlot)
{
    if (View.m_Index >= SceneView::kInstancedCount)
    {
        return;
    }

    struct SeenPlace
    {
        uint32_t m_Index;
        float m_Depth;
    };

    const size_t PlaceCount = View.m_Index == SceneView::kCamera ? m_Places.size() : m_ShadowPlaceCount;
    std::vector<std::vector<SeenPlace>> Seen(m_Levels.size());

    for (uint32_t Index = 0; Index < PlaceCount; ++Index)
    {
        const K_MATH::OrientedBox Box = K_MATH::ToView(View.m_View, m_Places[Index].m_Box);

        if (!m_Places[Index].m_bIsClipped && View.CanSee(Box, m_LeastSize))
        {
            Seen[View.SelectLevel(Box, m_LevelSizes)].push_back({ Index, -Box.m_Center.m_Z });
        }
    }

    for (size_t LevelIndex = 0; LevelIndex < Seen.size(); ++LevelIndex)
    {
        std::vector<SeenPlace>& Ours = Seen[LevelIndex];

        // The farthest first: 0x140867D20 (read).
        std::stable_sort(Ours.begin(), Ours.end(),
                         [](const SeenPlace& Left, const SeenPlace& Right) { return Left.m_Depth > Right.m_Depth; });

        std::vector<uint32_t> Indices;
        std::transform(Ours.begin(), Ours.end(), std::back_inserter(Indices), [](const SeenPlace& One) { return One.m_Index; });

        PlaceList& List = m_PlaceLists[View.m_Index * m_Levels.size() + LevelIndex];
        List.m_Count = WritePlaces(Device, List, Indices, FrameSlot) ? static_cast<uint32_t>(Indices.size()) : 0;
    }
}

bool SceneMesh::WritePlaces(rhi::Device& Device, PlaceList& List, std::span<const uint32_t> Places, uint32_t FrameSlot)
{
    if (Places.empty())
    {
        return true;
    }

    rhi::RefPtr<rhi::Buffer>& Buffer = List.m_Buffers[FrameSlot];

    // Most levels of detail are never seen by most views, so each gets its memory when it needs it for the first time, as in retail.
    if (!Buffer)
    {
        const uint32_t Size = static_cast<uint32_t>(m_Places.size() * sizeof(uint32_t));
        Buffer = Device.CreateBuffer({ rhi::BufferFlag_ShaderResource, Size, 1, nullptr, sizeof(uint32_t) });

        if (!Buffer)
        {
            return false;
        }

        List.m_Views[FrameSlot] = Device.CreateBufferView(*Buffer);
    }

    memcpy(Buffer->GetMemory(0), Places.data(), Places.size_bytes());

    return static_cast<bool>(List.m_Views[FrameSlot]);
}

bool SceneMesh::IsSeen(uint32_t View) const noexcept
{
    if (m_Kind != Kind::Instanced)
    {
        return !m_bIsClipped && (m_HiddenViews >> View & 1) == 0;
    }

    if (View >= SceneView::kInstancedCount)
    {
        return false;
    }

    const auto First = m_PlaceLists.begin() + static_cast<ptrdiff_t>(View * m_Levels.size());

    return std::any_of(First, First + static_cast<ptrdiff_t>(m_Levels.size()), [](const PlaceList& List) { return List.m_Count > 0; });
}

bool SceneMesh::CastsShadow(void) const noexcept
{
    const auto IsCaster = [](const Part& One) { return One.m_Visibility.m_bCastsShadow || One.m_Visibility.m_bCastsLampShadow; };
    const std::vector<Part>& Parts = m_Levels.front().m_Parts;

    return m_Traits.m_bCastsShadow && !m_bIsClipped && (m_Kind != Kind::Instanced || m_ShadowPlaceCount > 0) &&
           std::any_of(Parts.begin(), Parts.end(), IsCaster);
}

bool SceneMesh::CreateWorld(rhi::Device& Device, std::span<const K_MATH::CMatrix> Worlds)
{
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

        if (!m_Levels.front().m_LightmapUvs.empty())
        {
            const auto Translation = m_LightmapUvTransform.begin() + std::size(Constants.m_LightmapUvLinearTransform);
            std::copy(m_LightmapUvTransform.begin(), Translation, Constants.m_LightmapUvLinearTransform);
            std::copy(Translation, m_LightmapUvTransform.end(), Constants.m_LightmapUvTranslation);
        }

        m_MeshConstants = CreateConstants(Device, &Constants, sizeof(Constants));

        return static_cast<bool>(m_MeshConstants);
    }

    std::vector<InstanceTransform> Transforms;

    for (const K_MATH::CMatrix& World : Worlds)
    {
        Transforms.push_back({ rs::Matrix3x4(World), rs::Matrix3x4(World) });
    }

    m_InstanceTransforms = CreateElements(Device, Transforms);
    m_ShadowPlaceCount = static_cast<uint32_t>(Worlds.size());
    m_PlaceLists.resize(SceneView::kInstancedCount * m_Levels.size());

    return static_cast<bool>(m_InstanceTransforms);
}

bool SceneMesh::CreateBones(rhi::Device& Device)
{
    static constexpr SkinMatrix kIdentity = { { { 1.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f, 0.0f } } };

    const size_t BoneCount = GetHead().GetSkinBones().size();
    m_Bones.resize(BoneCount == 0 ? 0 : m_Kind == Kind::Moving || m_Kind == Kind::Placed ? kBoneBufferCount : 1);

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
    if ((m_Kind != Kind::Moving && m_Kind != Kind::Placed) || m_Bones.empty())
    {
        return;
    }

    const std::span<const tpGxMeshHead::SkinBone> Records = GetHead().GetSkinBones();
    m_CurrentBones = (m_CurrentBones + 1) % static_cast<uint32_t>(m_Bones.size());
    auto* Matrices = reinterpret_cast<SkinMatrix*>(m_Bones[m_CurrentBones].m_Buffer->GetMemory(0));
    Binder.Update({ Matrices, Records.size() });

    // Round the bones with the radius that each record has. Inferred: what retail makes this box of is not read.
    K_MATH::BoundingBox Box;

    for (size_t Index = 0; Index < Records.size(); ++Index)
    {
        K_MATH::CMatrix ToWorld;
        K_MATH::CMatrix ToBone;
        memcpy(ToWorld.m_Rows, Matrices[Index].m_Rows, sizeof(Matrices[Index].m_Rows));
        memcpy(ToBone.m_Rows, Records[Index].m_InverseRestMatrix, sizeof(ToBone.m_Rows));

        const float Radius = Records[Index].m_Radius;
        const K_MATH::CVector Place = K_MATH::Transform(ToWorld, K_MATH::Inverse(ToBone).GetColumn(K_MATH::kTranslationColumn));
        Box.Add(Place - K_MATH::CVector{ Radius, Radius, Radius });
        Box.Add(Place + K_MATH::CVector{ Radius, Radius, Radius });
    }

    // The world of a moving one is the identity.
    m_WorldBox = K_MATH::MakeBox(Box.GetCorners(), m_World);
    m_Box = K_MATH::MakeOrientedBox(Box, m_World);

    // The places of a moving one are in the bones, so this only counts the versions of its materials. SetWorld does it for a placed one.
    if (m_Kind == Kind::Moving)
    {
        m_CurrentWorld = (m_CurrentWorld + 1) % kWorldCount;
        WriteOwnConstants();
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

        if (m_Kind == Kind::Placed || m_Kind == Kind::Moving)
        {
            OwnConstants& Own = Result.m_OwnConstants.emplace_back();
            Own.m_Buffer = Device.CreateBuffer({ rhi::BufferFlag_Constant, Buffers[Index].m_Size, kWorldCount });

            for (uint32_t Slot = 0; Own.m_Buffer && Slot < kWorldCount; ++Slot)
            {
                Own.m_Views[Slot] = Device.CreateConstantBufferView(*Own.m_Buffer, Slot);
                memcpy(Own.m_Buffer->GetMemory(Slot), Values.data(), Values.size());
            }

            Own.m_Values = std::move(Values);
        }
    }

    return Result;
}

std::unique_ptr<SceneMesh::PassMaterial> SceneMesh::CreatePass(rhi::Device& Device, const MaterialParameters& Source,
                                                               const MaterialPipelineInitializerBase& Pass,
                                                               const MeshVariation& Variation) const
{
    auto Result = std::make_unique<PassMaterial>();
    Result->m_pParameters = &Source;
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
        }
        else
        {
            Set->SetConstants("SystemCbMesh", m_MeshConstants);
        }
    }

    return Result;
}

bool SceneMesh::Initialize(rhi::Device& Device, const res::ResourcePack& MeshPack, std::span<const K_MATH::CMatrix> Worlds,
                           Kind MeshKind, const MeshLightmap* Lightmap, const MeshSwitches& Switches)
{
    const auto* Asset = MeshPack.GetAsset<AssetMeshV2>();
    m_Kind = MeshKind;

    if (Asset == nullptr || Worlds.empty())
    {
        return false;
    }

    m_LeastSize = Asset->GetScreenSize();

    for (uint32_t Index = 0; Index < Asset->GetLevelCount(); ++Index)
    {
        const ResMesh* Mesh = Asset->GetMesh(Index);

        // All levels hang on the same bones. Ours: retail does not look.
        if (Mesh == nullptr || Mesh->GetMeshHead() == nullptr ||
            (Index > 0 && Mesh->GetMeshHead()->GetSkinBones().size() != GetHead().GetSkinBones().size()))
        {
            capgras::Log("%s: level of detail %u is no use", MeshPack.GetName().GetText(), Index);
            break;
        }

        m_Levels.push_back({ Mesh });
        m_LevelSizes.push_back(Asset->GetScreenSize(Index));

        // The lightmap is for the finest level alone; the others take the light of the probes (0x1400F19B0 and 0x140046390, read).
        if (Index == 0 && Lightmap != nullptr && !CreateLightmapUvs(Device, *Lightmap, m_Levels.back()))
        {
            return false;
        }
    }

    if (m_Levels.empty() || !CreateWorld(Device, Worlds) || !CreateBones(Device))
    {
        return false;
    }

    for (uint32_t Index = 0; Index < m_Levels.size(); ++Index)
    {
        CreateLevel(Device, *Asset, Index, Switches);
    }

    // Ours: only for a mesh that stays where it is. Retail moves the boxes with the others that are pieces of a level.
    const auto IsPiece = [](const Level& One) { return (One.m_pMesh->GetMeshHead()->m_Flags & tpGxMeshHead::kIsPieceOfLevelBit) != 0; };
    m_bHasPartBoxes = m_Kind == Kind::Fixed && m_Bones.empty() && std::any_of(m_Levels.begin(), m_Levels.end(), IsPiece);

    if (m_bHasPartBoxes)
    {
        SetPartBoxes(Worlds.front());
    }

    return !m_Levels.front().m_Parts.empty();
}

/** @brief The switches of the shaders that follow from the mesh and from its owner. In 0x140046390 (read). */
static std::vector<VariantOverride> MakeOverrides(const MeshSwitches& Switches, bool IsInstanced, bool HasLightmap)
{
    const std::pair<const char*, bool> All[] = {
        { "TPSVAR_ENABLE_INSTANCING", IsInstanced },
        { "TPSVAR_ENABLE_LIGHTMAP", HasLightmap && !IsInstanced },
        { "TPSVAR_ENABLE_DITHER", Switches.m_bDithers },
        { "TPSVAR_ENABLE_ALPHA_DISSOLVE", Switches.m_bDissolves },
        { "TPSVAR_ENABLE_RIM_EMISSIVE", Switches.m_bHasRimLight },
        { "TPSVAR_ENABLE_WORLD_OVERRIDE", Switches.m_bHasOwnWorlds },
    };
    std::vector<VariantOverride> Overrides;

    for (const auto& [Name, bIsOn] : All)
    {
        if (bIsOn)
        {
            Overrides.push_back({ Name, 1 });
        }
    }

    return Overrides;
}

void SceneMesh::CreateLevel(rhi::Device& Device, const AssetMeshV2& Asset, uint32_t Index, const MeshSwitches& Switches)
{
    static constexpr uint32_t kFullPrecisionUvBit = 0x100;

    Level& Target = m_Levels[Index];
    const std::vector<VariantOverride> Overrides =
        MakeOverrides(Switches, m_Kind == Kind::Instanced, !Target.m_LightmapUvs.empty());
    const tpGxMeshHead& Head = *Target.m_pMesh->GetMeshHead();

    for (const tpGxMeshHead::MaterialSlot& Slot : Head.GetMaterials())
    {
        const IAssetMaterialV2* Material = Asset.FindMaterial(Index, Slot.m_Name.Get());
        Target.m_Materials.push_back(Material != nullptr ? CreateParameters(Device, *Material) : MaterialParameters());

        if (Material == nullptr)
        {
            capgras::Log("%s: no material for %s", Target.m_pMesh->GetName(), Slot.m_Name.Get());
        }
    }

    // The same material needs another pipeline for vertices with another number of bones.
    std::map<std::tuple<uint32_t, uint32_t, uint32_t>, const PassMaterial*> Known;
    const std::span<const MaterialPipelineInitializerBase* const> Passes = GetMaterialPasses();

    for (const tpGxMeshHead::SubMesh& Source : Head.GetSubMeshes())
    {
        const tpGxMeshHead::Shape& Shape = Head.GetShapes()[Source.m_Shape];
        const MaterialParameters& Material = Target.m_Materials[Source.m_Material];
        Part New;
        New.m_Name = Shape.m_Bone < Head.m_BoneCount ? Head.GetBones()[Shape.m_Bone].m_Name.Get() : "";
        New.m_pShape = &Target.m_pMesh->GetShapes()[Source.m_Shape];
        New.m_FirstIndex = Source.m_FirstIndex;
        New.m_IndexCount = Source.m_IndexCount;
        New.m_LocalBox = { { Source.m_BoxMin[0], Source.m_BoxMin[1], Source.m_BoxMin[2] },
                           { Source.m_BoxMax[0], Source.m_BoxMax[1], Source.m_BoxMax[2] } };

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
        m_Traits.m_bCastsShadow |= Flags.m_bCastsShadow != 0;

        if (m_Kind != Kind::Instanced && !Target.m_LightmapUvs.empty())
        {
            New.m_LightmapUvs = Target.m_LightmapUvs[Source.m_Shape];
        }

        MeshVariation Variation;
        Variation.m_Overrides = Overrides;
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

        Target.m_Parts.push_back(std::move(New));
    }
}

void SceneMesh::SetPartBoxes(const K_MATH::CMatrix& World) noexcept
{
    for (Level& Detail : m_Levels)
    {
        for (Part& One : Detail.m_Parts)
        {
            One.m_Box = K_MATH::MakeOrientedBox(One.m_LocalBox, World);
        }
    }
}

void SceneMesh::CountPlaces(uint32_t& Places, uint32_t& Triangles, uint32_t& SeenPlaces, uint32_t& SeenTriangles) const noexcept
{
    static constexpr uint32_t kCornersPerTriangle = 3;

    const auto CountTriangles = [](const Level& Source, uint32_t HiddenBit)
    {
        uint32_t Corners = 0;

        for (const Part& One : Source.m_Parts)
        {
            Corners += One.m_Visibility.m_bShown && (One.m_HiddenViews & HiddenBit) == 0 ? One.m_IndexCount : 0;
        }

        return Corners / kCornersPerTriangle;
    };

    const uint32_t PlaceCount = m_Kind == Kind::Instanced ? static_cast<uint32_t>(m_Places.size()) : 1;
    Places += PlaceCount;
    Triangles += PlaceCount * CountTriangles(m_Levels.front(), 0);

    if (m_Kind != Kind::Instanced)
    {
        const bool IsThere = IsSeen(SceneView::kCamera);
        SeenPlaces += IsThere ? 1 : 0;
        SeenTriangles += IsThere ? CountTriangles(m_Levels[m_CurrentLevel], 1u << SceneView::kCamera) : 0;
        return;
    }

    for (size_t Index = 0; Index < m_Levels.size(); ++Index)
    {
        const uint32_t Count = GetPlaces(SceneView::kCamera, Index).m_Count;
        SeenPlaces += Count;
        SeenTriangles += Count * CountTriangles(m_Levels[Index], 0);
    }
}

size_t SceneMesh::GetPartCount(uint32_t Pass) const noexcept
{
    const std::vector<Part>& Parts = m_Levels.front().m_Parts;

    return static_cast<size_t>(
        std::count_if(Parts.begin(), Parts.end(), [Pass](const Part& One) { return One.m_Passes[Pass] != nullptr; }));
}

bool SceneMesh::CreateLightmapUvs(rhi::Device& Device, const MeshLightmap& Lightmap, Level& Target)
{
    const std::span<const tpGxMeshHead::Shape> Shapes = Target.m_pMesh->GetMeshHead()->GetShapes();
    const auto IsSame = [](const tpGxMeshHead::Shape& Shape, uint32_t Size) { return Shape.m_VertexCount == Size; };

    // Retail compares the number of all vertices, for each level of detail (0x140046390, read). A mesh that does not fit gets the probes.
    if (!std::equal(Shapes.begin(), Shapes.end(), Lightmap.m_ShapeSizes.begin(), Lightmap.m_ShapeSizes.end(), IsSame))
    {
        capgras::Log("%s does not fit its lightmap", Target.m_pMesh->GetName());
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

        Target.m_LightmapUvs.push_back(Device.CreateVertexBufferView(*Buffer, 0, MeshLightmap::kUvStride));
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

void SceneMesh::SetIndirectLight(rhi::DescriptorSet& Set, const IndirectLight& Light, bool HasLightmap) const
{
    using PassSampler = MaterialPipelineInitializerBase::PassSampler;

    static constexpr const char* kProbeNames[] = { "texProbeCoeffR", "texProbeCoeffG", "texProbeCoeffB" };

    const GxCentral& Central = GxCentral::GetInstance();
    const rhi::RefPtr<rhi::Sampler>& Smooth = Central.GetSampler(PassSampler::LinearClamp);

    if (HasLightmap)
    {
        rhi::RefPtr<rhi::TextureView> Irradiance;
        rhi::RefPtr<rhi::TextureView> Direction;
        const bool HasLight = Light.m_pLightmaps != nullptr && Light.m_pLightmaps->Find(m_LightmapId, Irradiance, Direction);
        Set.SetTexture("texIrradiance", HasLight ? Irradiance : Light.m_Black, Smooth);
        Set.SetTexture("texDirection", HasLight ? Direction : Light.m_Black, Smooth);
    }

    // Water asks for them even with a lightmap: 0x1408C3570 (read) binds them for every mesh. Whoever does not ask does not get them.

    Set.SetTexture("texProbeIndirection", Light.m_ProbeIndirection, Central.GetSampler(PassSampler::PointClamp));

    for (size_t Index = 0; Index < std::size(kProbeNames); ++Index)
    {
        Set.SetTexture(kProbeNames[Index], Light.m_ProbeCoefficients[Index], Smooth);
    }
}

void SceneMesh::Draw(rhi::CommandList& Commands, const MeshPassContext& Context) const
{
    if (m_Kind != Kind::Instanced)
    {
        DrawLevel(Commands, Context, m_Levels[m_CurrentLevel], nullptr);
        return;
    }

    for (size_t Index = 0; Context.m_View < SceneView::kInstancedCount && Index < m_Levels.size(); ++Index)
    {
        const PlaceList& Places = GetPlaces(Context.m_View, Index);

        if (Places.m_Count > 0)
        {
            DrawLevel(Commands, Context, m_Levels[Index], &Places);
        }
    }
}

void SceneMesh::DrawLevel(rhi::CommandList& Commands, const MeshPassContext& Context, const Level& Source, const PlaceList* Places) const
{
    const auto Hold = [](const rhi::ConstantBufferView* View)
    {
        if (View != nullptr)
        {
            const_cast<rhi::ConstantBufferView*>(View)->AddRef();
        }

        return rhi::RefPtr<rhi::ConstantBufferView>::Adopt(const_cast<rhi::ConstantBufferView*>(View));
    };

    for (const Part& One : Source.m_Parts)
    {
        const PassMaterial* Material = One.m_Passes[Context.m_Pass];
        const bool IsThere = One.m_Visibility.IsIn(Context.m_View) && (One.m_HiddenViews >> Context.m_View & 1) == 0;

        if (Material == nullptr || !IsThere)
        {
            continue;
        }

        const ScenePassPipeline& Pipeline = *Material->m_Pipeline;

        rhi::DescriptorSet& Set = *Material->m_Descriptors[Context.m_FrameSlot];
        Set.SetConstants("SystemCbScene", Hold(Context.m_pScene));
        Set.SetConstants("SystemCbLightProbe", Hold(Context.m_pLightProbe));
        Set.SetConstants("SystemCbShadowGenerate", Hold(Context.m_pShadow));
        Set.SetConstants("SystemCbRimLight", Hold(Context.m_pRimLight));

        if (Context.m_pIndirectLight != nullptr)
        {
            SetIndirectLight(Set, *Context.m_pIndirectLight, !Source.m_LightmapUvs.empty());
        }

        if (Context.m_pBindings != nullptr)
        {
            Context.m_pBindings->Apply(Set, Material->m_pMaterial->GetMasterName());
        }

        if (Places != nullptr)
        {
            Set.SetTexture("SystemBuffInstanceIndex", Places->m_Views[Context.m_FrameSlot]);
        }

        if (m_Kind == Kind::Placed)
        {
            Set.SetConstants("SystemCbMesh", m_WorldViews[m_CurrentWorld]);
        }

        if (m_bHasOwnValues)
        {
            for (size_t Index = 0; Index < Material->m_pParameters->m_OwnConstants.size(); ++Index)
            {
                const char* const Name = Material->m_pMaterial->GetConstantBuffers()[Index].m_Name.m_Text.Get();
                Set.SetConstants(Name, Material->m_pParameters->m_OwnConstants[Index].m_Views[m_CurrentWorld]);
            }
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
            if (const rhi::VertexBufferView* const pStream = FindStream(One, Pipeline.m_Streams[Slot]); pStream != nullptr)
            {
                Commands.SetVertexBuffer(*pStream, Slot);
                continue;
            }

            // Retail binds nothing for a stream that the shape does not have, so what was drawn before stays bound. Ours are zeros. The hair of
            // some people has no second texture coordinates (measured).
            Commands.ClearVertexBuffer(Slot);
        }

        Commands.SetIndexBuffer(*One.m_pShape->m_Indices);
        Commands.DrawIndexed(One.m_IndexCount, One.m_FirstIndex, 0, Places != nullptr ? Places->m_Count : 1);
    }
}

} // namespace tp::gx
