#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "capgras/ByteRange.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/rhi/Format.h"

namespace tp::gx
{

/**
 * @brief What a vertex stream holds: the byte in its record. 0x140878840 (read) turns a shader's semantic name into these numbers
 * through the tables at 0x14151C150 and 0x14151C170. The names are the semantics' own.
 */
enum class MeshSemantic : uint8_t
{
    Position = 0,
    Normal = 1,
    Tangent = 2, // w is the sign of the bitangent (measured: always 1 or -1)
    Color = 3,
    TexCoord = 4,
    BoneIndex = 5,
    BoneWeight = 6, // one float fewer than the shape has influences; the last weight is what is missing to 1
    LightmapUv = 7,
};

/**
 * @brief The payload of a .rmesh document: a mesh's header. The type name and its id are retail's (the BXON header, 0x140842B40);
 * the field names are ours. The shapes and streams are read from the creation of their buffers, 0x140873DB0; the rest is measured
 * over 74 meshes: docs/formats/meshes_materials.md.
 */
struct tpGxMeshHead
{
    static constexpr uint32_t kTypeId = 0xB9470F88;
    static constexpr uint32_t kHasDataBit = 0x80000000;
    static constexpr uint32_t kIsPieceOfLevelBit = 0x10000; // of m_Flags; its parts are left out one by one (0x1407D6D60, read)
    static constexpr size_t kFloatsPerVector = 3;
    static constexpr int32_t kNoParent = -1;

    /** @brief A node of the skeleton or, in a level, of the scene the mesh was made in. */
    struct Bone
    {
        fnd::RelPtr<char> m_Name;
        int32_t m_Parent; // kNoParent for the root
        float m_Rotation[4]; // a quaternion, x y z w
        float m_Scale[3];
        float m_Translation[3];
    };

    /**
     * @brief A bone that vertices follow; their bone indices count these. Read in 0x1408534F0, the matrices measured over 20,632 records of
     * 314 meshes. A mesh with a skeleton file beside it has the skeleton's bones here in their order, the others have bones of m_Bones.
     */
    struct SkinBone
    {
        static constexpr int32_t kOfSkeleton = -1;

        fnd::RelPtr<char> m_Name;
        int32_t m_Bone; // the bone of m_Bones with this name, or kOfSkeleton: the skeleton's bone with this record's number
        float m_Radius; // the skeleton's, but for a few
        float m_RestMatrix[16]; // from the bone to the model; if m_Bone is a bone, to the parent, as long as that has a record too
        float m_InverseRestMatrix[16]; // from the model to the bone; both row after row, the translation in the fourth column
    };

    /** @brief The name of a material PACK without its folder and "mtl_" (measured but for the case of the letters). */
    struct MaterialSlot
    {
        fnd::RelPtr<char> m_Name;
        fnd::RelPtr<char> m_Unknown04; // an empty text in every file seen
        uint32_t m_InfluencesPerVertex; // the largest of the shapes that use the slot (measured)
    };

    /** @brief One attribute of every vertex of a shape, tightly packed. */
    struct Stream
    {
        uint64_t m_Offset; // from the first vertex byte
        uint32_t m_SemanticIndex;
        uint32_t m_Stride;
        MeshSemantic m_Semantic;
        uint8_t m_Padding[7];
    };

    /** @brief Vertices with their own index list. Every stream of it becomes a buffer. */
    struct Shape
    {
        uint64_t m_IndexOffset; // in bytes, from the first index byte
        uint32_t m_Bone;
        uint32_t m_VertexCount;
        uint32_t m_IndexCount;
        uint32_t m_IndexSize;           // 2 or 4 bytes
        uint32_t m_InfluencesPerVertex; // bones; 0 without a skin
        uint32_t m_StreamCount;
        fnd::RelPtr<Stream> m_Streams;
        uint8_t m_Padding[4];
    };

    /** @brief The triangles of a shape that share a material: one draw. */
    struct SubMesh
    {
        uint32_t m_Shape;
        uint32_t m_Material;
        uint32_t m_FirstIndex;
        uint32_t m_IndexCount;
        float m_BoxMin[kFloatsPerVector];
        float m_BoxMax[kFloatsPerVector];
    };

    float m_BoxMin[kFloatsPerVector];
    float m_BoxMax[kFloatsPerVector];
    uint32_t m_VertexDataSize;
    uint32_t m_VertexDataWord;
    uint32_t m_IndexDataSize;
    uint32_t m_IndexDataWord;
    uint32_t m_Flags; // bit 0: has a skin; bit 16: a piece of a level; bit 30: always set (measured)
    uint32_t m_BoneCount;
    fnd::RelPtr<Bone> m_Bones;
    uint32_t m_SkinBoneCount;
    fnd::RelPtr<SkinBone> m_SkinBones;
    uint32_t m_ShapeCount;
    fnd::RelPtr<Shape> m_Shapes;
    uint32_t m_MaterialCount;
    fnd::RelPtr<MaterialSlot> m_Materials;
    uint32_t m_SubMeshCount;
    fnd::RelPtr<SubMesh> m_SubMeshes;

    /** @brief Where the vertices and the indices begin in the file's bytes. 0x140873CA0 (read). */
    uint32_t GetVertexDataOffset(void) const noexcept { return m_VertexDataWord & ~kHasDataBit; }
    uint32_t GetIndexDataOffset(void) const noexcept { return m_IndexDataWord & ~kHasDataBit; }

    std::span<const Bone> GetBones(void) const noexcept { return { m_Bones.Get(), m_BoneCount }; }
    std::span<const SkinBone> GetSkinBones(void) const noexcept { return { m_SkinBones.Get(), m_SkinBoneCount }; }
    std::span<const Shape> GetShapes(void) const noexcept { return { m_Shapes.Get(), m_ShapeCount }; }
    std::span<const MaterialSlot> GetMaterials(void) const noexcept { return { m_Materials.Get(), m_MaterialCount }; }
    std::span<const SubMesh> GetSubMeshes(void) const noexcept { return { m_SubMeshes.Get(), m_SubMeshCount }; }
    static std::span<const Stream> GetStreams(const Shape& Owner) noexcept { return { Owner.m_Streams.Get(), Owner.m_StreamCount }; }

    /** @brief Whether every table and text lies inside Bytes and what they name fits together and into the data sizes. Ours. */
    bool IsIntact(const capgras::ByteRange& Bytes) const noexcept;

    /**
     * @brief Whether the file's bytes hold every vertex and index, and no index names a vertex that is not there. Ours; needs a
     * header that IsIntact.
     */
    bool FitsData(std::span<const uint8_t> Data) const noexcept;
};

static_assert(sizeof(tpGxMeshHead::Bone) == 48);
static_assert(sizeof(tpGxMeshHead::SkinBone) == 140);
static_assert(sizeof(tpGxMeshHead::MaterialSlot) == 12);
static_assert(sizeof(tpGxMeshHead::Stream) == 24);
static_assert(sizeof(tpGxMeshHead::Shape) == 40);
static_assert(sizeof(tpGxMeshHead::SubMesh) == 40);
static_assert(offsetof(tpGxMeshHead, m_Shapes) == 0x40);
static_assert(sizeof(tpGxMeshHead) == 0x54);

/**
 * @brief How a stream's values are stored: the table at 0x140CF1028 (read), and for the bone weights the one at 0x140CF10A8, which
 * goes by the number of floats. Unknown for a stream whose stride is not that of its format; ours checks, retail does not.
 */
rhi::Format GetStreamFormat(MeshSemantic Semantic, uint32_t Stride) noexcept;

} // namespace tp::gx
