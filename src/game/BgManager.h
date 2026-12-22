#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "game/ResLevel.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/math/KMath.h"
#include "libtp/res/ResourcePack.h"

/** @brief Whether a part of a mesh is seen, and whether it casts a shadow. */
struct PartVisibility
{
    bool m_bShown = true;
    bool m_bCastsShadow = true;
};

/**
 * @brief What switching a group of parts does to the part called PartName, which has "pg" and the group's number in its name or is not
 * touched. 0x1406DC950 (read); that the two answers are "shown" and "casts a shadow" is inferred from the names.
 */
void ApplyPartGroup(const char* PartName, uint32_t Group, bool Shows, PartVisibility& Part);

/**
 * @brief The background: the level's meshes, lights and gimmicks. Class name, StaticMesh and the singleton are retail's (RTTI). Built so
 * far: what the title's level needs, meshes and lights.
 */
class BgManager
{
public:
    /** @brief A mesh of the level that never moves. Name from RTTI (vtable 0x140ADCCF0): a plain object, no actor. */
    struct StaticMesh
    {
        /** @brief Slot 0. */
        virtual ~StaticMesh(void) = default;

        /** @brief What the groups switched so far make of a part. Ours: retail writes it into the mesh's parts. */
        PartVisibility GetPart(const char* PartName) const;

        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack; // +0x08
        float m_Scale = 1.0f;                                // +0x10
        tp::K_MATH::CQuaternion m_Rotation;                  // +0x14
        tp::K_MATH::CVector m_Position;                      // +0x24
        uint32_t m_Id = 0;                                   // +0x75E0
        tp::K_MATH::CMatrix m_World;

        struct GroupSwitch
        {
            uint32_t m_Group;
            bool m_bShows;
        };

        std::vector<GroupSwitch> m_Switches;
    };

    /** @brief 0x140119900 (read). */
    static BgManager& GetInstance(void);

    /** @brief Asks for the PACK snow/bg/<Level>. 0x1400F2DC0 (read). */
    void Load(const char* Level);

    /** @brief Whether that PACK is there. */
    bool IsLevelReady(void) const noexcept { return m_Level && m_Level->IsReady(); }
    bool HasLevel(void) const noexcept { return static_cast<bool>(m_Level); }

    /** @brief Whether a PACK of the level could not be loaded. Ours: retail would wait for ever. */
    bool HasFailed(void) const noexcept;

    /** @brief Goes through the level's records: asks for the meshes and adds the lights. 0x1400F1200 with 0x140661750 (read). */
    void CreateFromLevel(void);

    /** @brief 0x1400F2760 (read). */
    bool AreMeshesReady(void) const noexcept;

    /** @brief Shows or hides a group of parts of every mesh. The loops of 0x14042CE60 over 0x14015A050 (read). */
    void SetPartGroupShown(uint32_t Group, bool Shows);

    /** @brief 0x1400F2C10 (read). */
    void Unload(void) noexcept;

    std::span<const std::unique_ptr<StaticMesh>> GetStaticMeshes(void) const noexcept { return m_StaticMeshes; }

private:
    void AddRecord(uint8_t Group, const LevelRecord& Record);
    void AddStaticMesh(const LevelStaticMesh& Record);

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Level;    // +0x177A0
    std::vector<std::unique_ptr<StaticMesh>> m_StaticMeshes; // +0x177D0
};
