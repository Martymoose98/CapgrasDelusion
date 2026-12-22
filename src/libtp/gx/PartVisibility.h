#pragma once

#include <cstdint>

#include "libtp/gx/SceneCulling.h"

namespace tp::gx
{

/** @brief Who draws a part of a mesh: the camera, the shadow maps of the sun, those of the lamps. The mask at +0x5C of a part (read). */
struct PartVisibility
{
    bool m_bShown = true;
    bool m_bCastsShadow = true;
    bool m_bCastsLampShadow = true;

    bool IsIn(uint32_t View) const noexcept
    {
        return View == SceneView::kCamera ? m_bShown : View == SceneView::kSpotLamp ? m_bCastsLampShadow : m_bCastsShadow;
    }
};

} // namespace tp::gx
