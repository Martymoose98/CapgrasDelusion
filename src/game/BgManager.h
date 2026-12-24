#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "game/CollisionWorld.h"
#include "game/Ladders.h"
#include "game/ResLevel.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/gx/SceneLight.h"
#include "libtp/gx/PartVisibility.h"
#include "libtp/math/Frustum.h"
#include "libtp/math/KMath.h"
#include "libtp/res/ResourcePack.h"

using tp::gx::PartVisibility;

/**
 * @brief What switching a group of parts does to the part called PartName, which has "pg" and the group's number in its name or is not
 * touched. 0x1406DC950 (read); that the two answers are "shown" and "casts a shadow" is inferred from the names.
 */
void ApplyPartGroup(const char* PartName, uint32_t Group, bool Shows, PartVisibility& Part);

/**
 * @brief The background: takes a level apart and keeps its meshes, local sky lights, ladders and gimmicks; lights and areas go to those who
 * have to do with them. One level at a time. Class name, StaticMesh, LocalSkylightData, GimmickData, EMTGimmickInfo and the singleton are
 * retail's (RTTI).
 */
class BgManager
{
public:
    /** @brief A mesh of the level that never moves. Name from RTTI (vtable 0x140ADCCF0): a plain object, no actor. */
    struct StaticMesh
    {
        /** @brief Slot 0. */
        virtual ~StaticMesh(void) = default;

        /**
         * @brief What becomes of a part: one with "shadow" in its name only casts one (0x1406DC620, read), then come the groups switched so
         * far, and nothing casts a shadow when the mesh does not. Ours: retail writes it into the mesh's parts.
         */
        PartVisibility GetPart(const char* PartName) const;

        /** @brief How much of it is there for a camera at this place: 0 for nothing, 1 for all. 0x1400EF720 (read). */
        float GetCameraFade(const tp::K_MATH::CVector& Camera) const noexcept;

        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack; // +0x08
        float m_Scale = 1.0f;                                // +0x10
        tp::K_MATH::CQuaternion m_Rotation;                  // +0x14
        tp::K_MATH::CVector m_Position;                      // +0x24
        uint32_t m_Id = 0;                                   // +0x75E0, by which the level's _gi PACK knows the mesh (0x1400F19B0, read)
        bool m_bCastsShadow = false;                         // +0x75E4
        bool m_bFades_maybe = false;                         // +0x75E5
        bool m_bCameraFade = false;                          // +0x75F4
        LevelMeshFade m_CameraFade = {};                     // +0x75F8
        tp::K_MATH::CMatrix m_World;

        struct GroupSwitch
        {
            uint32_t m_Group;
            bool m_bShows;
        };

        std::vector<GroupSwitch> m_Switches;

        static constexpr uint32_t kWhole = 0xFFFFFFFF; // in the place of a group: all of the mesh
    };

    /** @brief All places of one mesh, drawn together: plants, rocks. 0x14061B130 (read); the name is ours. */
    struct InstancedMesh
    {
        static constexpr size_t kMaxInstances = 2048; // 0x14061E390: the ones behind are left out

        struct Instance
        {
            tp::K_MATH::CMatrix m_World;
            bool m_bCastsShadow = false;
        };

        /** @brief What becomes of a part: one with "_shadow" in its name only casts one. At the end of 0x14061CA20 (read). */
        static PartVisibility GetPart(const char* PartName);

        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack;
        std::vector<Instance> m_Instances;
    };

    /** @brief A picture of the surroundings, taken inside the level, and the box in which it is used. Name from RTTI. */
    struct LocalSkylightData
    {
        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack;
        const LevelLocalSkyLight* m_pRecord = nullptr;
    };

    /** @brief An object that is there from the start. Name from RTTI. */
    struct GimmickData
    {
        std::string m_Name;
        tp::K_MATH::CVector m_Position;
        tp::K_MATH::CVector m_Angles; // degrees
        tp::K_MATH::CVector m_Scale;
    };

    /** @brief An object that an animation of an event moves. Name from RTTI. */
    struct EMTGimmickInfo
    {
        const char* m_Name; // without the folder; the bytes are the level's
        int32_t m_Number;
        uint32_t m_Id;
    };

    /** @brief 0x140119900 (read). */
    static BgManager& GetInstance(void);

    /** @brief Asks for the PACK snow/bg/<Level>. 0x1400F2DC0 (read). */
    void Load(const char* Level);

    /**
     * @brief Leaves a layer out of the next level: the scripts' _AddProhibitedWorkId. 0x1400EF590 and 0x1406E4330 (read).
     * @return false for one that is left out already.
     */
    bool AddProhibitedLayer(xp::LevelWorkID Layer);

    /** @brief 0x1400F2810 (read). */
    bool IsProhibitedLayer(xp::LevelWorkID Layer) const noexcept;

    /** @brief Whether that PACK is there. */
    bool IsLevelReady(void) const noexcept { return m_Level && m_Level->IsReady() && !(m_MeshParam && m_MeshParam->IsLoading()); }
    bool HasLevel(void) const noexcept { return static_cast<bool>(m_Level); }

    /** @brief Whether a PACK of the level could not be loaded. Ours: retail would wait for ever. */
    bool HasFailed(void) const noexcept;

    /** @brief Goes through the level's records: asks for the meshes and adds the lights. 0x1400F1200 with 0x140661750 (read). */
    void CreateFromLevel(void);

    /** @brief 0x1400F2760 (read). */
    bool AreMeshesReady(void) const noexcept;

    /** @brief Whether a PACK of the level is still on its way. Ours. */
    bool IsLoading(void) const noexcept;

    /**
     * @brief Puts the level's collision into the world, where nothing of it moves. 0x1400F0BB0 with 0x140151910 (read): the level's old
     * model is an actor there. The .cgol file counts; the collision in the .mdvl only does if there is none (0x1403F9100, read).
     */
    void PlaceCollision(void);

    /** @brief What of the level's collision is loaded, by its place in the file. */
    const std::array<CollisionMeshes, CollisionWorld::kPlaces>& GetCollisionMeshes(void) const noexcept { return m_CollisionMeshes; }

    /** @brief Shows or hides a group of parts of every mesh, and its collision. The loops of 0x14042CE60 over 0x14015A050 (read). */
    void SetPartGroupShown(uint32_t Group, bool Shows);

    /** @brief Shows or hides a mesh by its name, wherever it stands. 0x1400F07B0 and 0x140159FE0 (read), but for its collision. */
    void SetMeshShown(const char* pName, bool Shows);

    /** @brief How a group was switched last; none if it never was. Ours, as the next one. */
    std::optional<bool> FindPartGroup(uint32_t Group) const noexcept;

    /** @brief As it was then: with none like the level comes, where its collision is taken to be on (inferred). */
    void RestorePartGroup(uint32_t Group, std::optional<bool> Before);

    /** @brief 0x1400F2C10 and 0x1400EFFB0 (read), which lets go of the meshes a little later. */
    void Unload(void) noexcept;

    /** @brief Gives back everything, before the resource manager ends. Ours. */
    void Finalize(void) noexcept;

    /** @brief Forgets the layers to leave out. 0x1400F2460 (read), called once, when the game itself starts. */
    void ClearProhibitedLayers(void) noexcept { m_ProhibitedLayers.clear(); }

    std::span<const std::unique_ptr<StaticMesh>> GetStaticMeshes(void) const noexcept { return m_StaticMeshes; }

    /** @brief By the hash of the PACK's name. */
    const std::map<uint32_t, InstancedMesh>& GetInstancedMeshes(void) const noexcept { return m_InstancedMeshes; }

    std::span<const LocalSkylightData> GetLocalSkyLights(void) const noexcept { return m_LocalSkyLights; }

    /** @brief Makes the lights of rooms out of the records and their PACKs, once these are loaded. 0x1400F13D0 (read). */
    void CreateLocalSkyLights(void);

    /** @brief What CreateLocalSkyLights made. The renderer takes the first (0x1407E8710, read). */
    std::span<const tp::gx::SceneLocalSkyLight> GetSceneLocalSkyLights(void) const noexcept { return m_SceneLocalSkyLights; }

    std::span<const LevelClipBoxes* const> GetClipBoxes(void) const noexcept { return m_ClipBoxes; }

    /** @brief The boxes in which nothing is to be seen from this place. 0x14061FC50 (read). */
    std::vector<tp::K_MATH::OrientedBox> FindHiddenBoxes(const tp::K_MATH::CVector& Camera) const;
    std::span<const GimmickData> GetGimmicks(void) const noexcept { return m_Gimmicks; }
    std::span<const EMTGimmickInfo> GetEmtGimmicks(void) const noexcept { return m_EmtGimmicks; }

    /** @brief Those of the map's model from 2010, which most maps with ladders have: its numbered places. 0x1404091B0 (read). */
    std::vector<Ladder> MakeLaddersOfModel(void) const;

    /** @brief These, and those of the level, whose ends it pairs up. 0x1400F1150 (read). */
    std::vector<Ladder> MakeLadders(void) const;

    /** @brief The level that is there, or null. Ours, for those who are not built yet and need its records. */
    const LevelData* GetLevel(void) const noexcept;

    /** @brief The level's PACK "<level>_gi" with its bounced light, or null. Every level that has one needs it by itself (measured). */
    const tp::res::ResourcePack* GetLighting(void) const noexcept;

private:
    struct LadderEnd
    {
        int32_t m_Number;
        tp::K_MATH::CVector m_Position;
        tp::K_MATH::CVector m_Angles;
    };

    void AddRecord(uint8_t Group, const LevelRecord& Record);
    void AddLight(uint8_t Group, const LevelRecord& Record);
    void AddStaticMesh(const LevelStaticMesh& Record);
    void AddInstance(const LevelStaticMesh& Record);
    bool CanBeInstanced(const LevelStaticMesh& Record) const noexcept;

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Level;     // +0x177A0
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_MeshParam; // +0x84E10 is its table
    std::vector<std::unique_ptr<StaticMesh>> m_StaticMeshes;  // +0x177D0
    std::map<uint32_t, InstancedMesh> m_InstancedMeshes;      // +0x84E30
    std::vector<GimmickData> m_Gimmicks;                      // +0xCD090
    std::vector<EMTGimmickInfo> m_EmtGimmicks;                // +0x1152C0
    std::vector<LadderEnd> m_LadderEnds;                      // +0x117848
    std::vector<LocalSkylightData> m_LocalSkyLights;          // +0x117F50
    std::vector<tp::gx::SceneLocalSkyLight> m_SceneLocalSkyLights; // +0x118020
    std::vector<xp::LevelWorkID> m_ProhibitedLayers;          // +0x1180D0
    std::vector<const LevelClipBoxes*> m_ClipBoxes;           // +0x122D18
    std::array<CollisionMeshes, CollisionWorld::kPlaces> m_CollisionMeshes;
    std::array<PlacedCollision, CollisionWorld::kPlaces> m_PlacedCollision; // only what belongs to a part group
};

/**
 * @brief The light of a room, still without its picture: the record gives the box and the place of the picture from its own place.
 * In 0x1400F13D0 (read).
 */
tp::gx::SceneLocalSkyLight MakeLocalSkyLight(const LevelLocalSkyLight& Record) noexcept;
