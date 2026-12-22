#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "cgl/collision/Contacts.h"
#include "cgl/collision/PlaceGrid.h"

namespace cgl::collision
{

/** @brief A mesh, with the corners where they are now. 208 bytes in retail; the class has no type information, the name is ours. */
struct Mesh
{
    std::vector<CgoTriangle> m_Triangles;
    std::vector<CVector> m_Vertices;
    std::shared_ptr<const std::vector<uint8_t>> m_pAtRest; // for a mesh on bones: the corners as the file has them
    CgoMesh::Vertices m_Kind = CgoMesh::Vertices_Fixed;
    uint16_t m_Bone = CgoMesh::kNone;
    Bounds m_Bounds;
};

/** @brief Spheres, capsules and boxes that belong together. 176 bytes in retail; the name is ours. */
struct ShapeSet
{
    std::vector<SphereShape> m_Spheres;
    std::vector<CapsuleShape> m_Capsules;
    std::vector<BoxShape> m_Boxes;

    void AddSphere(const Sphere& Shape, uint16_t Surface) { m_Spheres.push_back({ Shape, Surface }); }

    /** @brief 0x140095B90 (read). */
    void AddCapsule(const Capsule& Shape, uint16_t Surface);

    /** @brief 0x140095AC0 (read). */
    void AddBox(const TurnedBox& Shape, uint16_t Surface) { m_Boxes.push_back({ Shape, Surface }); }

    /** @brief The volumes round all of them. 0x140093BB0 (read). */
    Bounds MakeBounds(void) const noexcept;
};

/** @brief Whose a thing is: the two numbers of the game's handle to an actor, both 0 for nobody. Retail keeps the actor's address. */
struct Owner
{
    uint32_t m_Index = 0;
    uint32_t m_Serial = 0;
};

/** @brief A mesh or a set of shapes that has been placed in the world. 120 bytes in retail; the name is ours. */
struct Instance
{
    static constexpr uint32_t kSwitchedOff = 0x80000000; // in m_Groups: no question finds it

    uint32_t m_Id = 0;
    uint32_t m_Groups = 0; // a bit for each group it is in
    Owner m_Owner;
    std::unique_ptr<Placement> m_pPlacement; // none if it stands where it was made, and will not move
    Mesh* m_pMesh = nullptr;                 // one of the two; bones move its corners
    const ShapeSet* m_pShapes = nullptr;
    PlaceGrid::Entry* m_pEntry = nullptr;
    Bounds m_Bounds;
};

/**
 * @brief Everything that can be bumped into. Class name from RTTI (vtable 0x140B7FE50). Retail writes changes and questions into two lists
 * and works through them later, but everyone who writes into one does so at once and one at a time (0x14009A240, 0x140099C80, read): ours
 * does them where they are asked for.
 */
class CollisionManager
{
public:
    /** @brief A number for a mesh, a set or an instance. The upper bits say which it is, the lower 16 where it is kept; 0 is none. */
    using Id = uint32_t;

    static constexpr Id kNone = 0;
    static constexpr Id kMeshBit = 0x01000000;
    static constexpr Id kShapesBit = 0x02000000;
    static constexpr Id kPlacedMeshBit = 0x04000000;
    static constexpr Id kPlacedShapesBit = 0x08000000;
    static constexpr Id kMovableBit = 0x10000000;

    /** @brief How many of each there may be. 0x140352650 (read). */
    static constexpr uint32_t kMaxMeshes = 4096;
    static constexpr uint32_t kMaxPlacedMeshes = 8192;
    static constexpr uint32_t kMaxShapeSets = 1024;
    static constexpr uint32_t kMaxPlacedShapes = 2048;
    static constexpr uint32_t kMaxMovable = 2048;

    CollisionManager(void);

    CollisionManager(const CollisionManager&) = delete;
    CollisionManager& operator=(const CollisionManager&) = delete;

    /** @brief A mesh of a file, without the triangles that have no area. 0x140099840 with 0x14009F7B0 and 0x14009A300 (read). */
    Id AddMesh(const MeshView& Source);

    /** @brief The same mesh once more, for a thing whose bones move it. 0x140099800 (read). */
    Id CopyMesh(Id Source);

    /** @brief 0x140099A20 (read). What was placed of it has to go first. */
    void RemoveMesh(Id Which) noexcept;

    /** @brief 0x1400997F0 with 0x14009F710 (read). */
    Id AddShapes(ShapeSet Source);

    /** @brief 0x1400999A0 (read). */
    void RemoveShapes(Id Which) noexcept;

    /** @brief Places a mesh or a set where it was made. 0x1400990C0 and 0x140098F60 (read). */
    Id Place(Id What, uint32_t Groups);

    /** @brief Places one that can be moved. 0x140099010 and 0x140098EB0 (read). */
    Id Place(Id What, const CMatrix& Where, uint32_t Groups);

    /** @brief 0x140099A30 and 0x1400999B0 (read). */
    void Remove(Id Placed) noexcept;

    /** @brief 0x140099BC0 and 0x140099AA0 (read). */
    void SetGroups(Id Placed, uint32_t Groups) noexcept;

    /** @brief 0x140099C40 and 0x140099B20 (read). */
    void SetOwner(Id Placed, const Owner& Whose) noexcept;

    /** @brief Does nothing to one that was placed without a matrix. 0x140099C00 and 0x140099AE0, 0x140096060 (read). */
    void Move(Id Placed, const CMatrix& Where) noexcept;

    /**
     * @brief Moves the corners of a mesh with the bones of what it belongs to. 0x140099B60 with 0x14009CC70 (read).
     * @param pBones how each bone has moved from where the mesh was made
     */
    void MoveWithBones(Id Placed, const CMatrix* pBones) noexcept;

    const Instance* GetInstance(Id Placed) const noexcept;
    const Mesh* GetMesh(Id Which) const noexcept;

    /** @brief The three corners of a triangle where the mesh was made. 0x140099510 (read). */
    bool GetTriangle(Id Placed, int32_t Face, CVector& A, CVector& B, CVector& C) const noexcept;

    /** @brief The identity for one that was placed without a matrix, or is not there. 0x140099260 (read). */
    CMatrix GetMatrix(Id Placed) const noexcept;

    /**
     * @brief The nearest thing in the way, nothing if there is none. 0x140099C80 (read).
     * @param Ignored groups; what is in any of them is not asked
     */
    Contact Cast(const Segment& Ray, uint32_t Ignored);
    Contact Touch(const Sphere& Ball, uint32_t Ignored);
    Contact Touch(const Capsule& Moved, uint32_t Ignored);

private:
    template <typename T>
    static uint32_t FindFree(std::vector<std::unique_ptr<T>>& Pool, uint32_t Capacity);

    Id Place(Id What, const CMatrix* pWhere, uint32_t Groups);
    std::vector<std::unique_ptr<Instance>>& GetPool(Id Placed) noexcept;
    Instance* FindInstance(Id Placed) const noexcept;
    Mesh* FindMesh(Id Which) const noexcept;
    void UpdateBounds(Instance& Thing) noexcept;

    /** @brief Sorts what the grid has found into meshes and sets, the nearest first, and leaves out what is too far away after all. */
    template <typename TMeasure>
    void Select(const std::vector<PlaceGrid::Entry*>& Found, uint32_t Ignored, const TMeasure& Measure);

    std::vector<std::unique_ptr<Mesh>> m_Meshes;           // +0x20
    std::vector<std::unique_ptr<Instance>> m_PlacedMeshes; // +0x40
    std::vector<std::unique_ptr<ShapeSet>> m_ShapeSets;    // +0x60
    std::vector<std::unique_ptr<Instance>> m_PlacedShapes; // +0x80
    uint32_t m_MovableCount = 0;                           // +0xA0 is where their matrices are
    PlaceGrid m_Grid;                                      // +0xE8
    std::vector<MeshCandidate> m_MeshCandidates;
    std::vector<ShapesCandidate> m_ShapesCandidates;
};

} // namespace cgl::collision
