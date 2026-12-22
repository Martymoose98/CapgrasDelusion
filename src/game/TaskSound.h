#pragma once

#include <string>

#include "game/SoundMap.h"
#include "libtp/fwk/GameLoopTask.h"
#include "libtp/res/ResourcePack.h"
#include "wwise/CAkAudioMgr.h"

/**
 * @brief The game's sound: loads the list of sounds and passes the game's numbers on to the engine as events. tp::fwk::TaskSound by RTTI,
 * the first task there is (priority 120, 0x140052C50, read); ours also does what tp::sound::SoundManager and the Cavia side's sound
 * object (0x1403CAA30, 0x1403CA110, read) do for the title.
 */
class TaskSound final : public tp::fwk::GameLoopTask
{
public:
    static TaskSound& GetInstance(void);

    /** @param GameFolder empty for the working folder, or ending in a slash */
    void SetGameFolder(const std::string& GameFolder) { m_GameFolder = GameFolder; }

    bool OnInitialize(State Next) override;
    bool OnFinalize(void) override;

    /** @brief The engine hears what was asked for in this frame. 0x1407CA4B0 (read); in which phase retail does it is not. */
    void OnPostUpdate(const tp::fwk::FrameInfo& Frame) override;

    /** @brief The player's settings, 0 to 1. What tp::fwk::SoundVolumeController does (0x14005E060 to 0x14005E200, read). */
    void SetVolumes(float Music, float Effects, float System, float Voices);

    /** @brief A sound effect by its number. 0x1403CAA30 (read). */
    void PlaySe(uint32_t Number);

    /** @brief Music by its number, in place of any other; it goes on when it is playing already. 0x1403CA110 (read). */
    void PlayBgm(uint32_t Number);

    /** @brief 0x1403CA720 (read): turns the fader down frame by frame, then stops the music. */
    void StopBgm(float Seconds);

private:
    std::string m_GameFolder;
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_List;
    snow::SoundMap m_Numbers;
    CAkAudioMgr m_Engine;
    uint32_t m_PlayingBgm = 0;
    bool m_bIsFadingOut = false; // +0x13888
    float m_FadeSeconds = 0.0f;  // +0x13880
    float m_FadeElapsed = 0.0f;  // +0x13884
    bool m_bIsReady = false;
};
