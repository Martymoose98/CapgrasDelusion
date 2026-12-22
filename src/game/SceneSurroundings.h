#pragma once

#include <optional>

#include "libtp/gx/SceneExposure.h"
#include "libtp/rs/SceneLights.h"
#include "libtp/rs/System.h"

/**
 * @brief The surroundings of the stage that is there, as the renderer takes them: exposure, post effects, sun, skies and fogs. Ours: retail
 * sets them on the nodes of its scene and in tp::fwk::GraphicsSettings (0x14035A120, read).
 */
class SceneSurroundings
{
public:
    /** @brief The settings go to the renderer, and the exposure follows the brightness of its last pictures. Once a frame. */
    void Update(tp::rs::System& Renderer, float DeltaSeconds);

    /** @brief What lights the next picture, but for the lamps. @param Ev an exposure that counts instead of the stage's. */
    void SetLights(tp::rs::SceneLights& Lights, std::optional<float> Ev = std::nullopt) const;

private:
    tp::gx::SceneExposure m_Exposure;
    bool m_bHasMeasured = false;
};
