#pragma once

#include <cstdint>

#include "game/CActor.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"

class CCamera;

/**
 * @brief Before the player enters a certain house the picture shows nothing but its door, which opens: _PlayBioDoor. Retail has no name for
 * it but that of the command. At 0x142B62BA0, begun in 0x14010D980 and gone on with in 0x14010BE80 (read). While it goes on the game stands
 * still; a button ends it.
 */
class DoorInterlude
{
public:
    static DoorInterlude& GetInstance(void);

    /** @param Kind of three doors, and for each two ways of the camera. The scripts only ever ask for 0. @return false for another one */
    bool Start(int32_t Kind);

    /** @param IsSkipped whether the player has pressed a button */
    void Update(float Seconds, bool IsSkipped);
    bool IsOn(void) const noexcept { return m_Step != Step::Off; }

    /** @brief At the end of a map. */
    void Clear(void) noexcept;

private:
    enum class Step : int32_t
    {
        Off = 0,
        Loads = 1, // ours: retail has the model there already
        Opens = 2,
    };

    void Open(void);
    void End(void);

    Step m_Step = Step::Off;
    int32_t m_Kind = 0;
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Model;
    CActor::Handle m_Door;             // +0x50
    CCamera* m_pCameraBefore = nullptr; // +0x58
    float m_Frame = 0.0f;
};
