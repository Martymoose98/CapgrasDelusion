#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "game/BgManager.h"
#include "game/CCamera.h"
#include "game/CTitleTask.h"
#include "game/LightManager.h"

/** @brief A mesh to draw: which one, where, and whether at all. */
struct MeshInstance
{
    std::string m_PackName;
    tp::K_MATH::CMatrix m_World; // rows of floats, for column vectors: the translation is in the fourth column
    bool m_bVisible = false;
    const BgManager::StaticMesh* m_pMesh = nullptr;

    /** @brief Whether a part of the mesh is shown, by the name of its node. */
    PartVisibility GetPart(const char* PartName) const { return m_pMesh->GetPart(PartName); }
};

/** @brief The lights that are on. */
struct LightState
{
    std::vector<PointLight> m_PointLights;
    std::vector<SpotLight> m_SpotLights;
};

/**
 * @brief The main menu's 3D scene for whoever draws it: what is there, where, the lights and the camera. Ours. It stands in for the parts
 * of retail that are not built, the title's sequence (0x14070AE10) and the Cavia part of the frame (0x140406210), and runs retail's
 * classes the way those do: TitleBG, BgManager, CTitleTask and TitleCamera.
 */
class TitleScene
{
public:
    TitleScene(void) = default;
    ~TitleScene(void) { Finalize(); }

    TitleScene(const TitleScene&) = delete;
    TitleScene& operator=(const TitleScene&) = delete;

    /** @brief Asks for the level. @param Endings EndingFlag; with neither ending D nor E retail shows nothing. */
    bool Initialize(uint32_t Endings);

    /** @brief Lets go of the level; before the resource manager ends. */
    void Finalize(void);

    bool IsLoading(void) const;

    /** @brief A PACK is missing or damaged; IsLoading stays true then, as retail would wait for ever. */
    bool HasFailed(void) const { return BgManager::GetInstance().HasFailed(); }

    /** @brief Once a frame, on the game's thread. */
    void Update(float DeltaSeconds);

    std::span<const MeshInstance> GetMeshes(void) const noexcept { return m_Meshes; }
    const CameraState& GetCamera(void) const { return CameraManager::GetInstance().GetState(); }
    const LightState& GetLight(void) const noexcept { return m_Light; }

    /** @brief The meshes of the title's effect. They come after the level; from then on their number stays, and they move. */
    std::span<const EffectModel> GetEffectModels(void) const noexcept { return CTitleTask::GetInstance().GetEffectModels(); }

private:
    void CollectScene(void);

    std::vector<MeshInstance> m_Meshes;
    LightState m_Light;
    bool m_bInitialized = false;
    bool m_bCollected = false;
};
