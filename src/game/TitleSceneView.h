#pragma once

#include <cstdint>
#include <vector>

#include "game/BackgroundScene.h"
#include "game/EffectMeshes.h"
#include "game/SceneSurroundings.h"
#include "game/TitleScene.h"
#include "libtp/gx/SceneMesh.h"
#include "libtp/rs/System.h"

/**
 * @brief The scene behind the title's menu on the screen: hands what is in a TitleScene to tp::rs::System, with the surroundings of the
 * title's stage. Ours: in retail all of it are nodes of one scene, which the renderer goes through by itself.
 */
class TitleSceneView
{
public:
    TitleSceneView(void) = default;

    TitleSceneView(const TitleSceneView&) = delete;
    TitleSceneView& operator=(const TitleSceneView&) = delete;

    /** @brief The scene is only read, and has to outlive the view. */
    bool Initialize(const TitleScene& Scene);

    /** @brief Lets go of everything; the render system has to be idle, and the scene's level still there. */
    void Finalize(void);

    /** @brief The scene's PACKs or the settings of the stages are still on their way. */
    bool IsLoading(void) const;

    /**
     * @brief Records the picture into every pixel of the back buffer. No pass may be open, and none is afterwards: a 2D layer goes on top
     * in a pass of its own. Nothing is recorded while the scene is not shown. The caller records GxCentral's copies before it.
     */
    void Record(tp::rhi::CommandList& Commands, float Seconds, uint32_t Width, uint32_t Height);

private:
    /** @brief Takes over what has moved, and returns everything that is seen. */
    std::vector<tp::gx::SceneMesh*> Update(const tp::rs::SceneCamera& Camera, float Aspect, float Seconds);

    const TitleScene* m_pScene = nullptr;
    tp::rs::System m_Renderer;
    BackgroundScene m_Background;
    EffectMeshes m_EffectMeshes;
    SceneSurroundings m_Surroundings;
    bool m_bCollected = false;
    float m_LastSeconds = 0.0f;
};
