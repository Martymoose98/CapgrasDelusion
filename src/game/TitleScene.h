#pragma once

#include <cstdint>
#include <span>

#include "game/BgManager.h"
#include "game/CCamera.h"
#include "game/CTitleTask.h"
#include "game/TitleBG.h"

/**
 * @brief The main menu's 3D scene for whoever draws it: its level is that of BgManager, its lamps are those of CLightMan. Ours. It stands in for the parts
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

    /** @brief Without an ending that has a scene it never is. */
    bool IsShown(void) const { return snow::TitleBG::GetInstance().IsShown(); }

    const CameraState& GetCamera(void) const { return CameraManager::GetInstance().GetState(); }

    /** @brief The meshes of the title's effect. They come after the level; from then on their number stays, and they move. */
    std::span<const EffectModel> GetEffectModels(void) const noexcept { return CTitleTask::GetInstance().GetEffectModels(); }

private:
    bool m_bInitialized = false;
};
