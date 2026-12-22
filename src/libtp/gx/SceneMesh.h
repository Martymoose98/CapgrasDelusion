#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <vector>

#include "libtp/gx/IMotionBinder.h"
#include "libtp/gx/MaterialPipeline.h"
#include "libtp/gx/MeshLightmap.h"
#include "libtp/gx/MeshSwitches.h"
#include "libtp/gx/PartVisibility.h"
#include "libtp/gx/PassBindings.h"
#include "libtp/gx/ResMesh.h"
#include "libtp/gx/SceneCulling.h"
#include "libtp/math/BoundingBox.h"
#include "libtp/math/KMath.h"

namespace tp::gx
{

class AssetMeshV2;

/** @brief What a pass gives every mesh it draws. Retail's scene pass pipeline (0x140906E20) carries the same. */
struct MeshPassContext
{
    uint32_t m_Pass = 0; // its number in GetMaterialPasses
    uint32_t m_FrameSlot = 0;
    uint32_t m_View = SceneView::kCamera; // whose parts and places are drawn
    const rhi::ConstantBufferView* m_pScene = nullptr;      // SystemCbScene
    const rhi::ConstantBufferView* m_pLightProbe = nullptr; // SystemCbLightProbe
    const rhi::ConstantBufferView* m_pShadow = nullptr;     // SystemCbShadowGenerate, for the shadow passes
    const IndirectLight* m_pIndirectLight = nullptr;        // for the G-buffer pass
    const rhi::ConstantBufferView* m_pRimLight = nullptr;   // SystemCbRimLight
    const PassBindings* m_pBindings = nullptr;              // what else the pass has for its materials
};

/** @brief What the materials of a mesh are, all taken together: which lists of a frame it is in follows from it. In 0x1407D76D0 (read). */
struct MeshTraits
{
    bool m_bHasSolid = false;
    bool m_bIsTransparent = false;
    bool m_bDistorts = false;
    bool m_bHasFur = false;      // +0x17D: for PassFurBlur
    bool m_bWritesDepth = false; // one part is enough to move the whole mesh to the lists of DepthOut
    bool m_bCastsShadow = false;
};

/**
 * @brief A mesh in the scene with its materials, at one place or at many. Class names from RTTI: tp::gx::SceneMeshV2 for one place, a node of
 * the scene, and SceneInstancedMeshV2 for many; what they share is read in 0x1407D76D0 and 0x1407D7250. Ours is one class.
 */
class SceneMesh
{
public:
    static constexpr uint32_t kFramesInFlight = 2;

    enum class Kind : uint8_t
    {
        Fixed,     // at one place
        Placed,    // at one place that can change in every frame; its bones, if any, can move in its own space
        Instanced, // at any number of places, with the shaders for that
        Moving,    // its bones get new matrices in every frame; they bring the mesh to its place, so the world is the identity
    };

    /** @brief At Worlds.size() places. False when nothing can be drawn. Lightmap is null for a mesh that the probes light. */
    bool Initialize(rhi::Device& Device, const res::ResourcePack& MeshPack, std::span<const K_MATH::CMatrix> Worlds, Kind MeshKind,
                    const MeshLightmap* Lightmap = nullptr, const MeshSwitches& Switches = {});

    /**
     * @brief For a moving or a placed mesh, once a frame, after SetWorld and before it is drawn: goes on to its next bones and lets the
     * binder fill them. 0x1407D5800 (read).
     */
    void UpdateBones(IMotionBinder& Binder);

    /** @brief For a placed mesh: where it is from the next picture on. Its last place stays known, for the velocity. */
    void SetWorld(const K_MATH::CMatrix& World);

    /**
     * @brief For a placed or a moving mesh: other numbers for a constant of its materials, for those that have it, or only of the one with
     * this name. They count from the next SetWorld or UpdateBones on. 0x14084CE80 with 0x14084E200 (read at their use).
     */
    void SetMaterialValue(const char* Name, std::span<const float> Values, const char* MaterialName = nullptr) noexcept;

    /** @brief The materials have the numbers of their files again. */
    void ResetMaterialValues(void);

    /** @brief The same for one constant, of all materials that have it or of the one with this name. */
    void ResetMaterialValue(const char* Name, const char* MaterialName = nullptr);

    /** @brief Which of its parts are seen, by the names of their nodes. In 0x1406DC950 (read). */
    void SetPartVisibility(const std::function<PartVisibility(const char* PartName)>& Choose);

    /** @brief Only the first Count of its places cast a shadow; at the start all do. In 0x14086AFE0 (read), one place at a time. */
    void SetShadowPlaces(uint32_t Count) noexcept { m_ShadowPlaceCount = Count; }

    /**
     * @brief Leaves out, for everyone, the places that lie in one of the boxes. 0x1407D4D10 and 0x1408687A0 (read).
     * @param Version another number whenever the boxes are others: what does not move is only looked at then.
     */
    void SetClipBoxes(std::span<const K_MATH::OrientedBox> Boxes, uint32_t Version) noexcept;

    /**
     * @brief Works out what of it a view sees, before it is drawn there: its places, its parts, and their level of detail. A mesh at one
     * place has the level that the camera chose last in the shadow maps, too. 0x1407D5C30 and 0x1408698E0 (read).
     */
    void Cull(rhi::Device& Device, const CullView& View, uint32_t FrameSlot);

    /** @brief What Cull has found for the view. */
    bool IsSeen(uint32_t View) const noexcept;

    /** @brief Whether some of it belongs into the shadow maps. */
    bool CastsShadow(void) const noexcept;

    /** @brief The parts that take part in the pass. 0x140907690 for one place, 0x140906EA0 for many (read). */
    void Draw(rhi::CommandList& Commands, const MeshPassContext& Context) const;

    /** @brief How many draws the last Initialize has prepared for a pass, at the first level of detail. Ours. */
    size_t GetPartCount(uint32_t Pass) const noexcept;

    /** @brief Of the first level of detail. */
    const tpGxMeshHead& GetHead(void) const noexcept { return *m_Levels.front().m_pMesh->GetMeshHead(); }

    size_t GetLevelCount(void) const noexcept { return m_Levels.size(); }

    /** @brief Adds the places and triangles of all of it at the finest level, and those that the camera sees. Ours, for tests. */
    void CountPlaces(uint32_t& Places, uint32_t& Triangles, uint32_t& SeenPlaces, uint32_t& SeenTriangles) const noexcept;

    const MeshTraits& GetTraits(void) const noexcept { return m_Traits; }
    Kind GetKind(void) const noexcept { return m_Kind; }

    /** @brief Where it stands, for sorting: the translation of its world. Ours for a moving one: the middle of its box. */
    const K_MATH::CVector& GetPlace(void) const noexcept { return m_Place; }

    /** @brief The box round it at all its places. */
    const K_MATH::BoundingBox& GetWorldBox(void) const noexcept { return m_WorldBox; }

private:
    static constexpr uint32_t kWorldCount = 3; // the last places of a placed mesh that may still be drawn with, 0x1408B5E00 (read)

    /** @brief A constant buffer of a material whose numbers can change in every frame. */
    struct OwnConstants
    {
        std::vector<uint8_t> m_Values;
        rhi::RefPtr<rhi::Buffer> m_Buffer;
        std::array<rhi::RefPtr<rhi::ConstantBufferView>, kWorldCount> m_Views;
    };

    /** @brief A material with its numbers on the GPU. tp::gx::SceneMaterialParameterV2 (RTTI), 0x14084CE90 (read). */
    struct MaterialParameters
    {
        const IAssetMaterialV2* m_pMaterial = nullptr;
        std::vector<rhi::RefPtr<rhi::ConstantBufferView>> m_Constants; // in the order of the master's
        std::vector<OwnConstants> m_OwnConstants;                      // likewise, of a placed or a moving one
    };

    /** @brief Brings the numbers to the buffers with which the mesh is drawn next. */
    void WriteOwnConstants(void) noexcept;

    /** @brief Hands the bytes of a constant to Apply, once for each material that has it. */
    template <typename Change>
    void ChangeConstant(const char* Name, const char* MaterialName, const Change& Apply);

    /** @brief A material in one pass, for the vertices of some of the shapes. */
    struct PassMaterial
    {
        const MaterialParameters* m_pParameters = nullptr;
        const IAssetMaterialV2* m_pMaterial = nullptr;
        std::unique_ptr<ScenePassPipeline> m_Pipeline;
        std::array<rhi::RefPtr<rhi::DescriptorSet>, kFramesInFlight> m_Descriptors;
    };

    struct Part
    {
        const char* m_Name = ""; // of its node
        PartVisibility m_Visibility;
        const ResMesh::ShapeBuffers* m_pShape = nullptr;
        rhi::RefPtr<rhi::VertexBufferView> m_LightmapUvs;
        uint32_t m_FirstIndex = 0;
        uint32_t m_IndexCount = 0;
        std::vector<const PassMaterial*> m_Passes; // by the pass's number; null where it has none
        K_MATH::BoundingBox m_LocalBox;            // of its vertices
        K_MATH::OrientedBox m_Box;                 // in the world, when the parts are looked at one by one
        uint32_t m_HiddenViews = 0;                // a bit for each view that does not see it
    };

    /** @brief A level of detail: 144 bytes in retail (0x1407D7250, read). */
    struct Level
    {
        const ResMesh* m_pMesh = nullptr;
        std::vector<MaterialParameters> m_Materials;                    // by the mesh's slots
        std::vector<rhi::RefPtr<rhi::VertexBufferView>> m_LightmapUvs; // by shape; none without a lightmap
        std::vector<Part> m_Parts;
    };

    /** @brief One of many places. 112 bytes in retail (0x140868010, read). */
    struct Place
    {
        K_MATH::OrientedBox m_Box;
        bool m_bIsClipped = false;
    };

    /** @brief The places that a view sees at one level of detail: "inst_idx". */
    struct PlaceList
    {
        std::array<rhi::RefPtr<rhi::Buffer>, kFramesInFlight> m_Buffers;
        std::array<rhi::RefPtr<rhi::BufferView>, kFramesInFlight> m_Views; // SystemBuffInstanceIndex
        uint32_t m_Count = 0;
    };

    /** @brief The matrices of the mesh's bones for one frame: "bonemtx_<name>". 0x1407D6D60 (read), which fills them with identities. */
    struct BoneBuffer
    {
        rhi::RefPtr<rhi::Buffer> m_Buffer;
        rhi::RefPtr<rhi::BufferView> m_View;
    };

    /** @brief How many of them a moving mesh has: one is written while the last two are still drawn with. +0x194 (read). */
    static constexpr uint32_t kBoneBufferCount = 3;

    bool CreateWorld(rhi::Device& Device, std::span<const K_MATH::CMatrix> Worlds);
    bool CreatePlaces(rhi::Device& Device, const K_MATH::CMatrix& World);
    void SetBox(std::span<const K_MATH::CMatrix> Worlds) noexcept;
    bool CreateBones(rhi::Device& Device);
    bool CreateLightmapUvs(rhi::Device& Device, const MeshLightmap& Lightmap, Level& Target);

    /** @brief The materials and the draws of a level of detail. 0x1407D7250 (read). */
    void CreateLevel(rhi::Device& Device, const AssetMeshV2& Asset, uint32_t Index, const MeshSwitches& Switches);

    /** @brief The boxes of the parts, for a piece of a level without a skin. 0x1407D8B00 and 0x1407D9490 (read). */
    void SetPartBoxes(const K_MATH::CMatrix& World) noexcept;
    void CullPlaces(rhi::Device& Device, const CullView& View, uint32_t FrameSlot);
    bool WritePlaces(rhi::Device& Device, PlaceList& List, std::span<const uint32_t> Places, uint32_t FrameSlot);
    void DrawLevel(rhi::CommandList& Commands, const MeshPassContext& Context, const Level& Source, const PlaceList* Places) const;
    const PlaceList& GetPlaces(uint32_t View, size_t Index) const noexcept { return m_PlaceLists[View * m_Levels.size() + Index]; }

    /** @brief A stream of a part's vertices, or null. The places in the lightmap are the only one that the mesh's file does not have. */
    static const rhi::VertexBufferView* FindStream(const Part& Owner, const VertexStream& Stream) noexcept;

    /** @brief What PassGBuffer sets for every mesh. 0x1408A40F0 (read). */
    void SetIndirectLight(rhi::DescriptorSet& Set, const IndirectLight& Light, bool HasLightmap) const;
    MaterialParameters CreateParameters(rhi::Device& Device, const IAssetMaterialV2& Material) const;
    std::unique_ptr<PassMaterial> CreatePass(rhi::Device& Device, const MaterialParameters& Source,
                                             const MaterialPipelineInitializerBase& Pass, const MeshVariation& Variation) const;

    Kind m_Kind = Kind::Fixed;
    std::vector<Place> m_Places;     // of a mesh at many
    uint32_t m_ShadowPlaceCount = 0; // of them those that cast a shadow
    std::vector<PlaceList> m_PlaceLists; // of a mesh at many: by view, then by level of detail
    std::vector<Level> m_Levels;         // +0xB8, the finest first
    std::vector<float> m_LevelSizes;     // +0xF0: the size on the screen from which on each is used
    float m_LeastSize = 0.0f;            // +0x174: nothing is drawn while it is smaller; 0: always drawn
    uint32_t m_CurrentLevel = 0;         // +0x240, of a mesh at one place
    uint32_t m_HiddenViews = 0;          // +0x68: a bit for each view that does not see it
    bool m_bIsClipped = false;           // +0x6C
    uint32_t m_ClipVersion = 0;
    bool m_bHasPartBoxes = false;        // +0x268
    K_MATH::OrientedBox m_Box;           // +0x20 of its place, of a mesh at one
    K_MATH::BoundingBox m_WorldBox;
    K_MATH::CVector m_Place;
    MeshTraits m_Traits;
    Geo::GeoGuid m_LightmapId;
    std::array<float, 6> m_LightmapUvTransform = {};
    rhi::RefPtr<rhi::ConstantBufferView> m_MeshConstants;  // SystemCbMesh
    K_MATH::CMatrix m_World;                               // of a placed one, the last
    rhi::RefPtr<rhi::Buffer> m_WorldConstants;             // its SystemCbMesh, some of them
    std::array<rhi::RefPtr<rhi::ConstantBufferView>, kWorldCount> m_WorldViews;
    uint32_t m_CurrentWorld = 0;
    bool m_bHasOwnValues = false; // the materials' numbers go with the world
    rhi::RefPtr<rhi::BufferView> m_InstanceTransforms;     // SystemBuffInstanceTrans
    std::vector<BoneBuffer> m_Bones;                       // +0x188; none for a mesh without a skin, one if it cannot move
    uint32_t m_CurrentBones = 0;                           // +0x190
    std::vector<std::unique_ptr<PassMaterial>> m_PassMaterials;
};

} // namespace tp::gx
