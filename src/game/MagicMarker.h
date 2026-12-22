#pragma once

#include "game/MagicSpec.h"
#include "libtp/effect_lib/CEffectMan.h"
#include "libtp/math/KMath.h"
#include "libtp/mot/Damping.h"

namespace snow
{

class ActorPlayable;

/** @brief The arrow that shows where a held magic will go. At +0x6DA20 of the player; the name is ours. */
class MagicMarker
{
public:
    ~MagicMarker(void) { Remove(); }

    /** @brief What it looks like, which has to stay. */
    void SetSpec(const MagicMarkerSpec* pSpec) noexcept { m_pSpec = pSpec; }

    /** @brief It is there, and points that way. 0x1406CF6E0 (read). @param IsSudden at once, and not little by little */
    void Show(const tp::K_MATH::CVector& Direction, bool IsSudden) noexcept;

    /** @brief It fades away. 0x1406CA4C0 (read). */
    void Hide(void) noexcept { m_Opacity.m_Goal = 0.0f; }

    /** @brief 0x1406B8570 (read), but for maps that are seen from the side. */
    void Update(const ActorPlayable& Player, float Seconds);

    void Remove(void) noexcept;

private:
    const MagicMarkerSpec* m_pSpec = nullptr;    // +0x6DA58
    tp::effect_lib::CEffectHandle m_Effect;      // +0x6DA20
    tp::K_MATH::CVector m_Direction;             // +0x6DA24
    tp::mot::CDampNo<float> m_Opacity{ 0.2f };   // +0x6DA30
};

} // namespace snow
