#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "game/SoundGameObject.h"
#include "libtp/math/KMath.h"

/** @brief A sound that was started; it can be over long since. Number 0: none. */
struct SoundHandle
{
    uint32_t m_Number = 0;

    explicit operator bool(void) const noexcept { return m_Number != 0; }
};

/**
 * @brief The sounds of the game's own side: effects by their numbers and in places, the sounds of a level, the layers of the music, and
 * whose ears hear it all. Class name from RTTI (vtable 0x140B91DD8); the one object is at 0x1415B2070. Retail keeps
 * voices apart, in channels of their own: 16 for talks and 4 for scenes; here they are sounds like all others.
 */
class CAudioMan
{
public:
    static constexpr size_t kMaxSounds = 256;            // +0x2060, 256 bytes each
    static constexpr size_t kMaxEnvironmentSounds = 64;  // CAudioMan::EnvironmentSeDesc, by RTTI
    static constexpr float kListenerDistance = 7.0f;     // metres; 0x1403C714B (read)

    static CAudioMan& GetInstance(void); // 0x140068750

    // Effects.

    /**
     * @brief An effect from a place, or from nowhere. 0x1403CAA90 and 0x1403CAC50 (read).
     * @param Position null: where it was when the object was used last, which only matters to sounds that are in space
     * @param Seconds until it has its volume
     * @param PitchCents how much higher than usual, 1200 to the octave; ours
     */
    SoundHandle PlaySe(uint32_t Number, const tp::K_MATH::CVector* Position, float Volume = 1.0f, float Seconds = 0.0f,
                       float PitchCents = 0.0f);

    /** @brief The same by the event's name, as motions and materials name their sounds. */
    SoundHandle PlaySe(const char* Name, const tp::K_MATH::CVector* Position, float Volume = 1.0f, float Seconds = 0.0f);

    /** @brief A sound of somebody who has an object of its own. 0x1403CAD70 (read). */
    SoundHandle PlaySe(const char* Name, tp::sound::GameObject& Object, float Volume = 1.0f, float Seconds = 0.0f);

    /**
     * @brief The voice of a line of text. Voices have no numbers: the name is "RA_" and that of the line,
     * "EID_4230_a0170_0010_TYK010_Y" for example. 0x1400C8C00 and 0x1403CBA00 (read). Nothing for a line that nobody speaks.
     */
    SoundHandle PlayVoice(const char* LineName, float Volume = 1.0f);

    /**
     * @brief The one sound of a scene of the story, by its name: "ma_" and that of the scene. 0x1403CB100 and 0x1403CB160 (read at their
     * caller, 0x140426AF0). How far it has come is known: it is the scene's clock.
     */
    SoundHandle PlayScene(const char* Name, float Volume, float Seconds);

    /** @brief The one with that name, as long as it plays. 0x1403C8400 (read). */
    SoundHandle FindScene(const char* Name) const noexcept;

    /** @brief How far it has come, in seconds; only for that of a scene. 0x1403CB4F0 (read). */
    double GetPosition(SoundHandle Sound) const;

    /** @brief For one that is on no object of somebody's own. */
    void SetPosition(SoundHandle Sound, const tp::K_MATH::CVector& Position);

    /** @brief 0x1403CBEC0 (read). */
    void SetVolume(SoundHandle Sound, float Volume, float Seconds);

    /** @brief 0x1403CBEE0 (read). */
    void Stop(SoundHandle Sound, float Seconds);

    /** @brief It stands still, or goes on. Ours, for programs that can stop a scene. */
    void SetPaused(SoundHandle Sound, bool IsPaused);

    /** @brief It goes on from another place, in seconds, or begins there. Ours. */
    void Seek(SoundHandle Sound, float Seconds);
    bool IsPlaying(SoundHandle Sound) const noexcept { return Find(Sound) != nullptr; } // 0x1403CB6D0 (read at its callers)

    /** @brief How long it is, in seconds; 0 as long as that is not known. 0x1403CB560 (read). */
    float GetDuration(SoundHandle Sound) const;
    size_t GetSoundCount(void) const noexcept { return m_Sounds.size(); }

    // A map.

    /** @brief A sound that a level has in a place; false when there are too many. 0x1403C90A0 (read). */
    /** @brief Whether what sounds in a map begins with it. +0x13894; the end of a map sets it back. */
    void SetResumesEnvironment(bool Value) noexcept { m_bResumesEnvironment = Value; }

    bool AddEnvironmentSound(uint32_t Number, const tp::K_MATH::CVector& Position, float Volume);

    /** @brief At the start of a map, before its script. 0x1403C96F0 and 0x1403C7CC0 (read). */
    void BeginMap(void);

    /** @brief At its end: what sounds fades out, and the level's sounds are forgotten. 0x1403C9A50 (read), 0x1403C7D90. */
    void EndMap(void);

    // Music.

    static constexpr uint32_t kMusicLayers = 4;

    /** @brief All of the music, 0 to 1. 0x1403CA680 (read). */
    void SetBgmVolume(float Volume, float Seconds);

    /** @brief The orchestra, the rhythm and two voices: each piece of music has some of them. 0x1403CA450 (read). */
    void SetBgmLayerVolume(uint32_t Layer, float Volume, float Seconds);

    /** @brief How much a place echoes: the value "SetReverb". 0x1403C9910 (read). */
    void SetReverb(float Amount);

    // The ears.

    /**
     * @brief Whether it is heard from near the player, or from the camera. The scripts' _SetListenerPoint, 0x1406FCC60 (read), and
     * _SetListenerOffset, 0x1406FCC20 (read).
     */
    void SetListenerNearPlayer(bool IsNear) noexcept
    {
        m_bIsListenerNearPlayer = IsNear;
        m_ListenerDistance = IsNear ? kListenerDistance : m_ListenerDistance;
    }
    void SetListenerDistance(float Metres) noexcept { m_ListenerDistance = m_bIsListenerNearPlayer ? Metres : m_ListenerDistance; }

    /**
     * @brief Once a frame: with the camera's eyes. Near the player means on the way from the player to the camera, and no farther than
     * the distance. 0x140710F60 and 0x1403C9750 (read).
     * @param Player null when nobody is played
     */
    void UpdateListener(const tp::K_MATH::CVector& Eye, const tp::K_MATH::CVector& Forward, const tp::K_MATH::CVector& Up,
                        const tp::K_MATH::CVector* Player);

    const tp::K_MATH::CVector& GetListenerPosition(void) const noexcept { return m_ListenerPosition; } // 0x1403C8510 (inferred)

    /** @brief What is over gives its object back. The part of 0x1403C7E60 (read) that has to do with sounds. */
    void Update(void);

    /** @brief Lets go of all objects, before the engine goes. Ours. */
    void Finalize(void) noexcept;

private:
    /** @brief One that plays. Retail's has 256 bytes and also waits for sounds that are not in memory yet (0x1403CBF20, read). */
    struct Sound
    {
        uint32_t m_Number = 0;
        uint32_t m_EventId = 0;
        AkPlayingId m_PlayingId = kAkInvalidPlayingId;
        AkGameObjectId m_ObjectId = kAkInvalidGameObject; // it may be gone before the sound is
        std::unique_ptr<tp::sound::GameObject> m_Pooled;  // empty when the object is somebody's own
    };

    struct EnvironmentSound
    {
        uint32_t m_Number = 0;
        tp::K_MATH::CVector m_Position;
        float m_Volume = 1.0f;
    };

    const Sound* Find(SoundHandle Which) const noexcept;
    SoundHandle Start(uint32_t EventId, tp::sound::GameObject* Object, const tp::K_MATH::CVector* Position, float Volume, float Seconds,
                      bool KeepsPosition = false, float PitchCents = 0.0f);

    /** @brief An object that is free, or a new one. snow::SoundPool, 0x1403CB3B0 (read). */
    std::unique_ptr<tp::sound::GameObject> TakeObject(void);

    std::vector<Sound> m_Sounds;
    std::vector<std::unique_ptr<tp::sound::GameObject>> m_FreeObjects;
    size_t m_ObjectCount = 0;
    uint32_t m_LastNumber = 0;
    std::vector<EnvironmentSound> m_EnvironmentSounds; // +0x13898
    bool m_bResumesEnvironment = false;                // +0x13894
    bool m_bIsListenerNearPlayer = false;              // 0x14435B00D
    float m_ListenerDistance = kListenerDistance;      // +0x13864
    tp::K_MATH::CVector m_ListenerPosition;
};
