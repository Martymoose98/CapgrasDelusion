#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "game/BgManager.h"
#include "game/CLightMan.h"
#include "libtp/gi/RuntimeManager.h"
#include "libtp/gx/SceneMesh.h"
#include "libtp/gx/SceneSpotLight.h"
#include "libtp/rhi/CommandList.h"
#include "libtp/rs/PassGroupLighting.h"
#include "libtp/rs/SceneLights.h"

/**
 * @brief The level that is loaded, as the renderer takes it: its meshes with their lightmaps, and its lamps. Ours: in retail BgManager and
 * CLightMan make the nodes of the scene themselves (0x14070F310 and 0x1403F5130, read).
 */
class BackgroundScene
{
public:
    /** @brief Makes everything for the level that BgManager has now. Once it is loaded, and again only after a Clear. */
    void Collect(void);

    /** @brief Takes over the parts and the groups of lamps that were switched since. Once a frame, before the picture is recorded. */
    void Update(void);

    /** @brief Lets go of everything; before BgManager lets go of the level, and with the render system idle. */
    void Clear(void);

    std::span<const std::unique_ptr<tp::gx::SceneMesh>> GetMeshes(void) const noexcept { return m_Meshes; }

    /** @brief The box round all of them. */
    const tp::K_MATH::BoundingBox& GetBox(void) const noexcept { return m_Box; }

    /** @brief The lamps that are on. They stay where they are until the next Update. */
    void SetLamps(tp::rs::SceneLights& Lights) const noexcept;

    /**
     * @brief The light that surfaces throw on each other: tells its solver what shines, brings the lightmaps that it has finished into
     * their textures, and has Lights point to them. Once a frame, before the picture is recorded, when the sun is set. The end of
     * tp::rs::System::SceneTraverse (0x1407EA961, read). tp::gi::GiManager has to be initialized before Collect.
     * @param View the camera's: from the world to where it looks.
     */
    void LightSurfaces(tp::rhi::CommandList& Commands, tp::rs::SceneLights& Lights, const tp::gi::GiSettings& Settings,
                       const tp::K_MATH::CMatrix& View);

private:
    /** @brief A mesh whose parts can be switched. */
    struct SwitchedMesh
    {
        tp::gx::SceneMesh* m_pMesh = nullptr;
        const BgManager::StaticMesh* m_pSource = nullptr;
        size_t m_SwitchCount = 0; // that it has seen
    };

    struct ShadowLight
    {
        std::unique_ptr<tp::gx::SceneSpotLight> m_Light;
        uint8_t m_Group = 0;
    };

    tp::gx::SceneMesh* AddMesh(const tp::res::ResourcePack& Pack, std::span<const tp::K_MATH::CMatrix> Worlds,
                               tp::gx::SceneMesh::Kind MeshKind, const tp::gx::MeshLightmap* Lightmap);
    /** @brief A lamp that scenes of the story use, now one and then another. */
    struct SceneLight
    {
        std::unique_ptr<tp::gx::SceneSpotLight> m_Light;
        bool m_bIsUsed = false; // in this frame
    };

    void AddShadowLight(const SpotLight& Source);
    tp::gx::SceneSpotLight* TakeSceneLight(const tp::gx::SpotLightDescription& Description);
    void CollectMeshes(void);

    /** @brief The lamps of the groups that are on. */
    void CollectLamps(void);

    /** @brief Those, and the lights that a scene has in this frame. Surfaces throw back only the first (inferred from is_lighting_gi_). */
    void CollectSceneLights(void);

    std::vector<std::unique_ptr<tp::gx::SceneMesh>> m_Meshes;
    std::vector<SwitchedMesh> m_SwitchedMeshes;
    tp::K_MATH::BoundingBox m_Box;
    std::vector<ShadowLight> m_ShadowLights;
    std::vector<const tp::gx::SceneSpotLight*> m_SpotLights; // of them those that are on
    std::vector<tp::rs::GroupLight> m_Lamps;

    std::vector<SceneLight> m_SceneShadowLights; // kept until Clear: a picture may still be drawn with them
    std::vector<const tp::gx::SceneSpotLight*> m_ShownSpotLights;
    std::vector<tp::rs::GroupLight> m_ShownLamps;
    uint16_t m_GroupsOn = 0;
    uint32_t m_LightPasses = 0; // that the solver has begun
    bool m_bHasSettled = false;
};
