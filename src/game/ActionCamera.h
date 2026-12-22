#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "game/LerpParameter.h"
#include "libtp/math/KMath.h"

namespace snow
{

namespace command
{
struct CameraLayer;
}

/** @brief The layers of the camera (CSnowCamera) that actions have for themselves. */
enum class ActionLayer : uint8_t
{
    View,
    Distance,
    FollowRate,
    HeightRate,
    Offset,
    Pitch, // no layer in retail but the sixth of the nine that turn the camera
};

static constexpr size_t kActionLayers = 6;

/**
 * @brief What an action has made of the camera, and the way back when the action or the state is over. Retail has an object for each of
 * these (command::CameraDistanceOffset::Work and its neighbours), which ends what it began when it goes; the name of this one is ours.
 */
class ActionCamera
{
public:
    /** @brief 0x140564AD0 (read). The first command of an action says how it goes back, a later one only if it wants to. */
    void Apply(const command::CameraLayer& Command, ActionLayer Layer, const tp::K_MATH::CVector& Value, bool Adds, bool EndsByHand);

    void EndAction(void) noexcept { End(m_OfAction); }
    void EndState(void) noexcept { End(m_OfState); }

private:
    struct Work
    {
        bool m_bHasWayBack = false; // +0x48
        bool m_bIsToEnd = false;    // whether +0xA0 has a function
        LerpOption m_WayBack;       // +0x4C
    };

    using Works = std::array<Work, kActionLayers>;

    /** @brief 0x140564E10 (read). */
    static void End(Work& Which, ActionLayer Layer) noexcept;
    static void End(Works& All) noexcept;

    Works m_OfAction;
    Works m_OfState;
};

} // namespace snow
