#pragma once

#include <string>

#include "game/SoundMap.h"
#include "libtp/fwk/GameLoopTask.h"
#include "libtp/math/KMath.h"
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

    /** @brief A WAV file that gets the sound in place of the speakers. Ours, for tests. */
    void SetOutputFile(const std::string& Path) { m_OutputFile = Path; }

    bool OnInitialize(State Next) override;
    bool OnFinalize(void) override;

    /** @brief The engine hears what was asked for in this frame. 0x1407CA4B0 (read); in which phase retail does it is not. */
    void OnPostUpdate(const tp::fwk::FrameInfo& Frame) override;

    /** @brief The player's settings, 0 to 1. What tp::fwk::SoundVolumeController does (0x14005E060 to 0x14005E200, read). */
    void SetVolumes(float Music, float Effects, float System, float Voices);

    /** @brief All silent, or as before: "system_mute_all" and "system_unmute_all". 0x1403C7E20 and 0x1403C7E30 (read). */
    void SetAllMuted(bool IsMuted);

    /** @brief A sound effect by its number, from nowhere. 0x1403CAA30 (read). CAudioMan has the ones that come from a place. */
    void PlaySe(uint32_t Number);

    /** @brief The same by the name of its event. 0x1403CAD70 (read). */
    void PlaySe(const char* Name);

    /** @brief The event of an effect's number; 0 without sound, and for a number that is not in the list. */
    uint32_t FindEffect(uint32_t Number) const { return m_bIsReady ? m_Numbers.FindEffect(Number) : 0; }

    /** @brief Music by its number, in place of any other; it goes on when it is playing already. 0x1403CA110 (read). */
    void PlayBgm(uint32_t Number);

    /** @brief 0x1403CA720 (read): turns the fader down frame by frame, then stops the music. */
    void StopBgm(float Seconds);

    /** @brief The number of the music, until it has faded out; -1 for none. 0x1403C9EE0 (read). */
    int32_t GetBgm(void) const noexcept { return m_PlayingBgm != 0 ? static_cast<int32_t>(m_PlayingBgm) : -1; }

    /** @brief The event of a voice; 0 without sound, and for a line that nobody speaks. */
    uint32_t FindVoice(const char* Name) const { return m_bIsReady ? m_Numbers.FindVoice(Name) : 0; }

    /**
     * @brief The voices as the packages name them: "english(us)" or "japanese(jp)".
     *
     * DELIBERATE DEVIATION: retail exchanges the three banks of the voices (0x1403C9440, read). Ours has read all banks at once, so when it
     * is running already it starts anew, and the music with it. Only the title's options can ask for that, where nothing else is heard.
     */
    void SetVoiceLanguage(const std::string& Language);

    /** @brief The other voices are the Japanese. 0x1403B06C0 (read). */
    bool HasEnglishVoices(void) const noexcept { return m_VoiceLanguage != "japanese(jp)"; }

    /** @brief A group of states and the one that shall be on, by their names. 0x1407CB240 (read). */
    void SetState(const char* Group, const char* State);

    /** @brief The same for one object: whose voice it has, for example. */
    void SetSwitch(const char* Group, const char* Value, AkGameObjectId ObjectId);

    // The engine for tp::sound::GameObject and CAudioMan. All of it does nothing without sound.

    bool IsRunning(void) const noexcept { return m_bIsRunning; }

    /** @brief 0x1407CB950 (read). kAkInvalidGameObject without sound. */
    AkGameObjectId CreateObject(const char* Name);
    void RemoveObject(AkGameObjectId ObjectId); // 0x1407CB5B0 (read)

    /** @brief The engine's x goes to the right, the game's to the left. 0x1407CB020 (read). */
    void PlaceObject(AkGameObjectId ObjectId, const tp::K_MATH::CVector& Position, const tp::K_MATH::CVector& Front,
                     const tp::K_MATH::CVector& Up);

    /** @brief How much higher than usual its sounds are, 1200 to the octave. Ours. */
    void SetPitch(AkGameObjectId ObjectId, float Cents);

    /** @brief The ears. 0x1407CAC80 and the start of 0x1407CA4B0 (read). */
    void PlaceListener(const tp::K_MATH::CVector& Position, const tp::K_MATH::CVector& Front, const tp::K_MATH::CVector& Up);

    /** @brief 0x1407CA140 (read). */
    AkPlayingId PostEvent(uint32_t EventId, AkGameObjectId ObjectId, bool KeepsPosition = false);
    void PostGlobalEvent(const char* Name); // 0x140053390 (read)

    /** @brief 0x1407CB3E0 (read). */
    void StopEvent(uint32_t EventId, AkGameObjectId ObjectId, AkPlayingId PlayingId, float Seconds);

    /** @brief A sound stands still, or goes on. Ours: whether the game ever asks for that was not seen. */
    void SetEventPaused(uint32_t EventId, AkGameObjectId ObjectId, AkPlayingId PlayingId, bool IsPaused);

    /** @brief Goes on from another place, in seconds. Ours. */
    void SeekEvent(AkPlayingId PlayingId, float Seconds);
    bool IsPlaying(AkPlayingId PlayingId) const { return m_Engine.GetPlayingMgr().Find(PlayingId).has_value(); } // 0x1407C85C0

    /** @brief How long a sound that plays is, in seconds; 0 while the engine has not come to it yet, and for one without an end. */
    float GetDuration(AkPlayingId PlayingId) const; // 0x1407C8960 (read)

    /**
     * @brief How far a sound has come, in seconds, at this very moment; 0 until it is heard, and when it was not posted to keep its
     * position. 0x1407C8A80 (read), with the seconds of its callers.
     */
    double GetSourcePosition(AkPlayingId PlayingId) const;

    /** @brief A value that sounds follow, by name; for everything, or for one object. 0x1407CB1E0 (read). */
    void SetValue(const char* Name, float Value, float Seconds, AkGameObjectId ObjectId = kAkInvalidGameObject);

private:
    void StartEngine(void);

    /** @brief The event of the music that shall play, if there is a list to find it in. */
    void StartBgm(void);

    std::string m_GameFolder;
    std::string m_OutputFile;
    std::string m_VoiceLanguage = "english(us)"; // retail starts with it as well (0x1407C8B20, read)
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_List;
    snow::SoundMap m_Numbers;
    CAkAudioMgr m_Engine;
    AkGameObjectId m_NextObject = 0; // 0x145146F20
    uint32_t m_PlayingBgm = 0; // until it has faded out
    bool m_bIsFadingOut = false; // +0x13888
    float m_FadeSeconds = 0.0f;  // +0x13880
    float m_FadeElapsed = 0.0f;  // +0x13884
    bool m_bIsRunning = false; // whether there is an engine
    bool m_bIsReady = false;   // and the list of numbers
};
