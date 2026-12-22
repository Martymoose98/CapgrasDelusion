#pragma once

#include <cstdint>
#include <vector>

#include "game/CollisionWorld.h"
#include "libtp/effect_lib/CEffectMan.h"

/**
 * @brief A wall that a script has put up lights where the player runs into it, as long as they do. In retail a part of the player
 * (+0x6B598) without type information; the name is ours. A script switches it on, and it is off at first.
 */
class ScriptWallLights
{
public:
    static ScriptWallLights& GetInstance(void);

    /** @brief The script's switch. 0x1406F4CD0 (read). */
    void SetOn(bool Value) noexcept;

    /** @brief The player has come to a wall. 0x1406A6990 (read): the light goes with the place, one for each wall. */
    void Touch(const CollisionHit& Wall);

    /** @brief Once a frame: a light whose wall was not touched since the last time goes out. 0x1406A7AF0 (read). */
    void Update(void) noexcept;

    /** @brief At the end of a map: it is off again. In 0x1406C6E00 (read). */
    void Clear(void) noexcept;

private:
    struct Light
    {
        uint32_t m_Wall = 0;
        bool m_bIsTouched = false;
        tp::effect_lib::CEffectHandle m_Effect;
    };

    bool m_bIsOn = false;        // +0x00
    std::vector<Light> m_Lights; // +0x08, a tree by the wall's number
};
