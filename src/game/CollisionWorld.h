#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "cgl/collision/CollisionManager.h"
#include "libtp/math/KMath.h"
#include "libtp/res/Kpk.h"
#include "libtp/res/ResourcePack.h"

/**
 * @brief What a thing is there for. A thing is in one group; a question is asked of several at once, as a mask of 1 << group. The first
 * six are the places in a .cgol file. The names are ours, after those of the meshes in the levels (docs/formats/collision.md).
 */
enum class CollisionGroup : int32_t
{
    Floor = 0,
    Wall = 1,
    CharacterWall = 2, // walls only for those who walk
    Solid = 3,         // floors and walls as they look, for what flies
    Trigger = 4,       // water and falls that kill
    ComputerWall = 5,  // walls only for those whom the computer moves
    Box = 6,           // round a box that can be pushed: CActorBox makes one (0x140165E90, read)
    Moving = 7,        // the first three of a thing that can move, once more
};

static constexpr uint32_t ToMask(CollisionGroup Group) noexcept { return 1u << static_cast<int32_t>(Group); }

/** @brief What a question found. 96 bytes in retail. */
struct CollisionHit
{
    bool m_bHit = false;           // +0x00
    tp::K_MATH::CVector m_Point;   // +0x10
    tp::K_MATH::CVector m_Normal;  // +0x20
    int32_t m_Material = 0;        // +0x30, the ground: stone, wood, grass
    int32_t m_Number = 0;          // +0x34
    cgl::collision::Owner m_Owner; // +0x38, the actor
    int32_t m_Group = 0;           // +0x40, the lowest group that the thing is in
    uint32_t m_Instance = 0;       // +0x44
    int32_t m_Face = 0;            // +0x48
    float m_U = 0.0f;              // +0x4C, where in the triangle
    float m_V = 0.0f;              // +0x50
    float m_Rest = 0.0f;           // +0x54
};

/** @brief The meshes of one place of a .cgol file. 32 bytes in retail. */
struct CollisionMeshes
{
    struct Entry
    {
        cgl::collision::CollisionManager::Id m_Mesh;
        uint32_t m_PartGroup; // kNoPartGroup for most
    };

    static constexpr uint32_t kNoPartGroup = cgl::collision::CgoMesh::kNone;

    std::vector<Entry> m_Entries;
};

/** @brief What an actor has placed of one group. 28 bytes in retail. */
struct PlacedCollision
{
    struct Entry
    {
        cgl::collision::CollisionManager::Id m_Instance;
        cgl::collision::CollisionManager::Id m_OwnMesh; // to be removed with the instance, or none
        uint32_t m_PartGroup;
    };

    std::vector<Entry> m_Entries;
    CollisionGroup m_Group = CollisionGroup::Floor;
};

/**
 * @brief The package with the collision of a model: a .cgol of the PACK or of one that it needs, or else what an .mdvl brings along.
 * Without parts when there is none. Part of 0x1403F9100 (read), where a .cgol wins, too.
 */
tp::res::Kpk FindCollision(const tp::res::ResourcePack& Pack);

/** @brief The file with the numbered places of a model, 'CCF', in the .mdvl of a PACK or of one that it needs; see ModelParts. */
std::span<const uint8_t> FindModelParts(const tp::res::ResourcePack& Pack);

/**
 * @brief The game's side of the collision: it loads and places what belongs to actors and levels, and asks what is in the way. Retail has
 * one object of it, at 0x14116DD90, without type information; the name is ours. The collision manager is at +0x50.
 */
class CollisionWorld
{
public:
    static constexpr int32_t kPlaces = 6; // in a .cgol file

    static CollisionWorld& GetInstance(void);

    /** @brief Loads the meshes of a CGOL. 0x140352B10 (read). */
    CollisionMeshes Load(std::span<const uint8_t> File);

    /** @brief 0x140353000 (read). */
    void Unload(CollisionMeshes& Meshes) noexcept;

    /**
     * @brief Places meshes that will not move; those of a part group go into pPlaced, so that they can be switched. 0x1403521B0 (read) with
     * its last argument set.
     */
    void PlaceFixed(const CollisionMeshes& Meshes, CollisionGroup Group, const cgl::collision::Owner& Whose, PlacedCollision* pPlaced);

    /** @brief Places a copy of the meshes that an actor can move. 0x1403521B0 (read) without its last argument. What is there stays. */
    void PlaceMovable(const CollisionMeshes& Meshes, CollisionGroup Group, const cgl::collision::Owner& Whose, PlacedCollision& Placed);

    /** @brief 0x1403530A0 (read). */
    void Remove(PlacedCollision& Placed) noexcept;

    /** @brief Takes away everything that is placed. 0x140352DA0 (read), at the end of a map. */
    void RemoveAll(void) noexcept;

    /** @brief 0x140353150 (read). */
    void SetEnabled(const PlacedCollision& Placed, bool IsEnabled) noexcept;

    /** @brief The same for the meshes of one part group. 0x140353210 (read). */
    void SetPartGroupEnabled(const PlacedCollision& Placed, uint32_t PartGroup, bool IsEnabled) noexcept;

    /** @brief 0x140353300 (read). */
    void Move(const PlacedCollision& Placed, const tp::K_MATH::CMatrix& Where) noexcept;

    /** @brief 0x1403535C0 (read). */
    void MoveWithBones(const PlacedCollision& Placed, const tp::K_MATH::CMatrix* pBones) noexcept;

    /** @brief From one point to another. Nothing for two that are the same or not finite. 0x140351AA0 (read). */
    CollisionHit CheckLine(const tp::K_MATH::CVector& From, const tp::K_MATH::CVector& To, uint32_t Groups);

    /** @brief 0x140351A70 (read). */
    CollisionHit CheckRay(const tp::K_MATH::CVector& From, const tp::K_MATH::CVector& Direction, float Length, uint32_t Groups);

    /** @brief 0x140351D10 (read). */
    CollisionHit CheckSphere(const tp::K_MATH::CVector& Center, float Radius, uint32_t Groups);

    /** @brief A sphere moved from one point to another. 0x1403516C0 (read). */
    CollisionHit CheckCapsule(const tp::K_MATH::CVector& From, const tp::K_MATH::CVector& To, float Radius, uint32_t Groups);

    /** @brief The floor below a point: from Above over it, Depth down. 0x140351F80 (read). */
    CollisionHit CheckFloor(const tp::K_MATH::CVector& Point, float Above, float Depth);

    /** @brief The corners of the triangle that was hit, where they are now. 0x140352480 (read). */
    bool GetTriangle(const CollisionHit& Hit, tp::K_MATH::CVector (&Corners)[3]) const noexcept;

    /** @brief Where the point that was hit is now, if what it is on has moved. 0x140352760 (read) but for its look at the actor. */
    tp::K_MATH::CVector GetPointNow(const CollisionHit& Hit) const noexcept;

    cgl::collision::CollisionManager& GetManager(void) noexcept { return m_Manager; }

private:
    CollisionHit MakeHit(const cgl::collision::Contact& Nearest) const noexcept;
    bool Forget(cgl::collision::CollisionManager::Id Instance) noexcept;

    cgl::collision::CollisionManager m_Manager; // +0x50
    std::vector<cgl::collision::CollisionManager::Id> m_Placed;
};
