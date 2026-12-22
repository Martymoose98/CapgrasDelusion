#pragma once

#include <cstdint>
#include <span>

#include "cgl/collision/Volumes.h"

namespace cgl::collision
{

/** @brief Three corners and what the ground is made of. The same in the file and in memory. */
struct CgoTriangle
{
    uint16_t m_Corners[3];
    uint16_t m_Surface; // the upper byte is a material, the lower one a number for scripts; 0xFFFF for walls
};

static_assert(sizeof(CgoTriangle) == 8);

/** @brief A mesh of a CGOL file (docs/formats/collision.md). Places are counted from the start of the file. */
struct CgoMesh
{
    /** @brief How the corners are stored, and with that what moves them. */
    enum Vertices : uint16_t
    {
        Vertices_Fixed = 0,     // CVector
        Vertices_OneBone = 1,   // CVector; the mesh hangs on m_Bone
        Vertices_BoneEach = 2,  // CgoVertexBone
        Vertices_FourBones = 3, // CgoVertexWeights
    };

    static constexpr uint16_t kVerticesMask = 3;
    static constexpr uint16_t kNone = 0xFFFF;

    uint16_t m_Unknown00; // 0
    uint16_t m_Size;      // 104, of this record
    AxisBox m_Box;        // the volumes are worked out again when the file is loaded
    Sphere m_Sphere;
    TurnedBox m_Turned;
    uint32_t m_VerticesOffset;
    uint32_t m_TrianglesOffset;
    uint16_t m_VertexCount;
    uint16_t m_TriangleCount;
    uint16_t m_Name; // which of the file's names
    uint16_t m_Bone; // kNone in most of the older files, 0 in newer ones, for meshes that hang on none
    uint16_t m_Flags;
    uint16_t m_PartGroup; // the "pg" group that it comes and goes with, or kNone
};

static_assert(sizeof(CgoMesh) == 104);

struct CgoVertexBone
{
    CVector m_Position;
    uint16_t m_Bone;
    uint16_t m_Zero;
};

static_assert(sizeof(CgoVertexBone) == 16);

struct CgoVertexWeights
{
    CVector m_Position;
    uint16_t m_Bones[4];
    float m_Weights[4];
};

static_assert(sizeof(CgoVertexWeights) == 36);

struct CgoHeader
{
    static constexpr char kMagic[4] = { 'C', 'G', 'O', 'L' };
    static constexpr uint32_t kNameSize = 32;

    char m_Magic[4];
    uint32_t m_Date_maybe;    // of the program that wrote it: 0x00090C0E and the like; 0 in newer files, as are the next two
    uint32_t m_Version_maybe; // 0x01000905 and the like
    uint32_t m_Unknown0C;
    uint32_t m_Unknown10; // 0, 1 or 3
    uint32_t m_HeaderSize;
    AxisBox m_Box; // round everything
    float m_LargestRadius_maybe;
    float m_Unknown34[2]; // 0 in newer files
    uint32_t m_MeshCount;
    uint32_t m_MeshesOffset; // a table of places
    uint32_t m_Unknown44;
    uint32_t m_Unknown48; // where the meshes start, or where the names do
    uint32_t m_Unknown4C;
    uint32_t m_Unknown50;
    uint32_t m_NameCount;
    uint32_t m_NamesOffset;
};

static_assert(sizeof(CgoHeader) == 92);

/** @brief A mesh to be loaded: views into the file. Retail's is 176 bytes, with the volumes. */
struct MeshView
{
    const char* m_pName = nullptr;
    std::span<const CgoTriangle> m_Triangles;
    std::span<const uint8_t> m_VertexBytes;
    uint32_t m_VertexCount = 0;
    CgoMesh::Vertices m_Vertices = CgoMesh::Vertices_Fixed;
    uint16_t m_Bone = CgoMesh::kNone;
    uint16_t m_PartGroup = CgoMesh::kNone;

    CVector GetPosition(uint32_t Index) const noexcept;
};

/** @brief 0x140091E70 (read): 12 bytes for fixed corners and those of one bone, 16 and 36 for the others. */
uint32_t GetVertexSize(CgoMesh::Vertices Vertices) noexcept;

/**
 * @brief A CGOL file. Class name from RTTI (vtable 0x140B7FE70; its base, CollisionFile, has nothing of its own that is used). Retail
 * trusts the file; ours looks once whether every place is inside.
 */
class CgoData
{
public:
    CgoData(void) = default;
    explicit CgoData(std::span<const uint8_t> File) noexcept;

    bool IsValid(void) const noexcept { return m_pHeader != nullptr; }
    const CgoHeader* GetHeader(void) const noexcept { return m_pHeader; }

    /** @brief 0x140092010 (read). */
    uint32_t GetMeshCount(void) const noexcept { return m_pHeader != nullptr ? m_pHeader->m_MeshCount : 0; }

    /**
     * @brief How many bytes the header, the table, the meshes and the names take together: all of them, if the file is what we think it is.
     * Ours, for checks.
     */
    size_t GetUsedSize(void) const noexcept;

    /** @brief 0x140091E70 (read). */
    MeshView GetMesh(uint32_t Index) const noexcept;

private:
    const CgoMesh* GetRecord(uint32_t Index) const noexcept;
    bool IsWhole(void) const noexcept;

    std::span<const uint8_t> m_File;
    const CgoHeader* m_pHeader = nullptr;
};

} // namespace cgl::collision
