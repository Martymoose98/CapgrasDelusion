#include "game/ScriptCommands.h"

#include <array>

#include "game/CAudioMan.h"
#include "game/CScriptMan.h"
#include "game/ScriptSounds.h"
#include "game/TaskSound.h"
#include "libtp/math/KMath.h"

using tp::K_MATH::CVector;

/** @brief What retail's command does too, as far as anything can be heard of it. */
static void DoNothing(ScriptCall&) {}

// ---- effects ----------------------------------------------------------------------------------------------------------------------------

/** @brief A number, one of eight slots, volume and seconds. 0x1406EF280 (read). */
static void PlayEffect(ScriptCall& Call, const CVector* pPosition)
{
    const auto Number = static_cast<uint32_t>(Call.GetInt(0));
    const auto Slot = static_cast<size_t>(static_cast<uint32_t>(Call.GetInt(1)));

    ScriptSounds::GetInstance().PlaySe(Number, Slot, Call.GetFloat(2), Call.GetFloat(3), pPosition);
}

static void PlaySe(ScriptCall& Call)
{
    PlayEffect(Call, nullptr);
}

/** @brief The place comes last. 0x1406EF120 (read). */
static void PlaySe3D(ScriptCall& Call)
{
    static constexpr size_t kX = 4;
    static constexpr size_t kY = 5;
    static constexpr size_t kZ = 6;
    const CVector Position = { Call.GetFloat(kX), Call.GetFloat(kY), Call.GetFloat(kZ) };

    PlayEffect(Call, &Position);
}

/** @brief The place is a point of the map's tables. 0x1406EF350 (read). */
static void PlaySeToPoint(ScriptCall& Call)
{
    static constexpr size_t kPoint = 4;
    tp::K_MATH::CMatrix Point;

    if (CScriptMan::GetInstance().FindPoint(Call.GetInt(kPoint), Point))
    {
        const CVector Position = Point.GetColumn(tp::K_MATH::kTranslationColumn);
        PlayEffect(Call, &Position);
    }
}

/** @brief 0x14070B7F0 (read). */
static void StopSe(ScriptCall& Call)
{
    ScriptSounds::GetInstance().StopSe(static_cast<size_t>(static_cast<uint32_t>(Call.GetInt(0))), Call.GetFloat(1));
}

/** @brief All sounds of a slot. 0x1407018A0 (read). */
static void SetSeVolume(ScriptCall& Call)
{
    ScriptSounds::GetInstance().SetSeVolume(static_cast<size_t>(static_cast<uint32_t>(Call.GetInt(0))), Call.GetFloat(1), Call.GetFloat(2));
}

/** @brief An event by its name, from nowhere. 0x1406EF4A0 (read). */
static void PlaySoundEvent(ScriptCall& Call)
{
    CAudioMan::GetInstance().PlaySe(Call.GetText(0), nullptr);
}

/** @brief 0x140709AA0 and 0x14070B730 (read). */
static void StartPathSound(ScriptCall& Call)
{
    ScriptSounds::GetInstance().StartPathSound(Call.GetInt(0), static_cast<uint32_t>(Call.GetInt(1)), Call.GetInt(2));
}

static void StopPathSound(ScriptCall& Call)
{
    ScriptSounds::GetInstance().StopPathSound(Call.GetInt(0), Call.GetInt(1));
}

// ---- music ------------------------------------------------------------------------------------------------------------------------------

/** @brief 0x1406EE840 (read). It has a volume and seconds too, for a value that no music follows (measured). */
static void PlayBgm(ScriptCall& Call)
{
    TaskSound::GetInstance().PlayBgm(static_cast<uint32_t>(Call.GetInt(0)));
}

/** @brief The number, then volume and seconds of the whole and of each layer. 0x1406EE980 (read). */
static void PlayBgmSetVolume(ScriptCall& Call)
{
    static constexpr size_t kFirstLayer = 3;
    CAudioMan& Audio = CAudioMan::GetInstance();

    PlayBgm(Call);
    Audio.SetBgmVolume(Call.GetFloat(1), Call.GetFloat(2));

    for (uint32_t Layer = 0; Layer < CAudioMan::kMusicLayers; ++Layer)
    {
        const size_t First = kFirstLayer + 2 * size_t{ Layer };
        Audio.SetBgmLayerVolume(Layer, Call.GetFloat(First), Call.GetFloat(First + 1));
    }
}

/** @brief 0x14070B6F0 (read). */
static void StopBgm(ScriptCall& Call)
{
    TaskSound::GetInstance().StopBgm(Call.GetFloat(0));
}

/** @brief -1 when there is none. 0x1406EB680 (read). */
static void GetPlayBgm(ScriptCall& Call)
{
    Call.Answer(TaskSound::GetInstance().GetBgm());
}

/** @brief 0x1406F7070 (read). */
static void SetBgmMasterVolume(ScriptCall& Call)
{
    CAudioMan::GetInstance().SetBgmVolume(Call.GetFloat(0), Call.GetFloat(1));
}

/** @brief 0x1406F6FE0 (read). */
static void SetBgmLayerVolume(ScriptCall& Call)
{
    CAudioMan::GetInstance().SetBgmLayerVolume(static_cast<uint32_t>(Call.GetInt(0)), Call.GetFloat(1), Call.GetFloat(2));
}

/** @brief Whether the music of the other game is chosen, which scripts ask before they name a piece. 0x1406ECCF0 and 0x1406F6C50 (read). */
static void IsAutomataBgmMode(ScriptCall& Call)
{
    Call.Answer(ScriptSounds::GetInstance().HasOtherMusic() ? 1 : 0);
}

static void SetAutomataBgmMode(ScriptCall& Call)
{
    ScriptSounds::GetInstance().SetOtherMusic(Call.GetInt(0) != 0);
}

// ---- values that sounds follow ----------------------------------------------------------------------------------------------------------

static constexpr char kEffectVolume[] = "SE_Volume";       // 0x1406FB330 with 0x1403C9970
static constexpr char kAmbienceVolume[] = "AM_Volume";     // 0x1406F3DC0
static constexpr char kSurroundingsVolume[] = "BA_Volume"; // 0x1406F6C80

/** @brief A volume and seconds, for everything that follows the value (read). */
template <const char* Name>
static void SetVolume(ScriptCall& Call)
{
    TaskSound::GetInstance().SetValue(Name, Call.GetFloat(0), Call.GetFloat(1));
}

/** @brief 0x140701150 (read). */
static void SetReverb(ScriptCall& Call)
{
    CAudioMan::GetInstance().SetReverb(Call.GetFloat(0));
}

/** @brief A group of states and one of them, by their names. 0x140701EB0 (read). */
static void SetSoundState(ScriptCall& Call)
{
    TaskSound::GetInstance().SetState(Call.GetText(0), Call.GetText(1));
}

// ---- the ears ---------------------------------------------------------------------------------------------------------------------------

/** @brief 0: at the camera, 1: near the player; anything else changes nothing. 0x1406FCC60 (read). */
static void SetListenerPoint(ScriptCall& Call)
{
    const int32_t Where = Call.GetInt(0);

    if (Where == 0 || Where == 1)
    {
        CAudioMan::GetInstance().SetListenerNearPlayer(Where == 1);
    }
}

/** @brief 0x1406FCC20 (read). */
static void SetListenerOffset(ScriptCall& Call)
{
    CAudioMan::GetInstance().SetListenerDistance(Call.GetFloat(0));
}

static constexpr ScriptCommand kSoundCommands[] = {
    { "_SetBattleVolume", &DoNothing }, // 0x1406F6E00 (read): the ten numbers are read by nothing that a search found
    { "_PlaySe", &PlaySe },
    { "_PlaySe3D", &PlaySe3D },
    { "_PlaySeToPoint", &PlaySeToPoint },
    { "_PlaySoundEvent", &PlaySoundEvent },
    { "_SetSeVolume", &SetSeVolume },
    { "_StartPathSound", &StartPathSound },
    { "_StopPathSound", &StopPathSound },
    { "_StopSe", &StopSe },

    { "_GetPlayBgm", &GetPlayBgm },
    { "_IsAutomataBgmMode", &IsAutomataBgmMode },
    { "_PlayBgm", &PlayBgm },
    { "_PlayBgmForce", &PlayBgm }, // 0x1406EE8D0 (read): stops the same piece, and then takes that back
    { "_PlayBgmSetVolume", &PlayBgmSetVolume },
    { "_SetAutomataBgmMode", &SetAutomataBgmMode },
    { "_SetBgmLayerVolume", &SetBgmLayerVolume },
    { "_SetBgmMasterVolume", &SetBgmMasterVolume },
    { "_StopBgm", &StopBgm },

    { "_SetAMVolume", &SetVolume<kAmbienceVolume> },
    { "_SetBAVolume", &SetVolume<kSurroundingsVolume> },
    { "_SetGameSeVolume", &SetVolume<kEffectVolume> },
    { "_SetReverb", &SetReverb },
    { "_SetSoundState", &SetSoundState },

    { "_SetListenerOffset", &SetListenerOffset },
    { "_SetListenerPoint", &SetListenerPoint },

    // All banks are there from the start. The names go into a list, and nothing is loaded for it (0x140418350 and 0x14041A1E0, read).
    { "_LoadSoundPack", &DoNothing },
    { "_UnloadSoundPack", &DoNothing },
    { "_UnloadSoundPackAll", &DoNothing },

    // Empty in this version: 0x14003CC50, a bare return.
    { "_SystemBgmDisable", &DoNothing },
    { "_SystemBgmEnable", &DoNothing },

    // CScriptPointSound (vtable 0x140BA8A18, read) starts nothing and is over in the next frame.
    { "_StartPointSound", &DoNothing },
    { "_StopPointSound", &DoNothing },
};

std::span<const ScriptCommand> GetSoundCommands(void) noexcept
{
    return kSoundCommands;
}
