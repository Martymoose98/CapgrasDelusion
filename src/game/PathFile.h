#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "libtp/math/KMath.h"

/**
 * @brief The file 'CPF', version 2: ways through a map for the camera, the player and others, and which of them go on together. The name of
 * the format is in the file, all other names are ours. 0x14040DAC0 (read).
 */
struct CpfHeader
{
    static constexpr uint8_t kVersion = 2;

    char m_Magic[3]; // "CPF"
    uint8_t m_Version;
    int32_t m_WayCount;
    int32_t m_Names; // the models of those whom the script does not bring
    // int32_t m_Ways[m_WayCount], int32_t m_SceneCount, int32_t m_Scenes; all of them are counted from the beginning of the file
};

/** @brief Where somebody is at a time, and what begins there. */
struct CpfKey
{
    /** @brief Below 0 it is as in the key before. */
    enum Value : size_t
    {
        Value_FieldOfView = 0, // degrees
        Value_MotionStart = 1, // frames
        Value_MotionBlend = 2, // seconds
        Value_MotionSpeed = 3,
        Value_CameraShake = 4,
        Value_Volume = 5,
        Value_BlurPower = 6,
        Value_PictureSeconds = 7, // until the picture is gone; of a blur its second number
        Value_EffectSize = 8,
        Value_TimeSpeed = 9,   // of the whole game
        Value_AreaFrames = 11, // that the change takes
        Value_Count = 16,
    };

    /** @brief What becomes of the picture. In 0x14040CB20 (read). */
    enum class Picture : int32_t
    {
        Stays = 0,
        BlursByFirstKind = 1, // away from its middle, 0x1403598E0
        BlursBySecondKind = 2,
        TurnsBlack = 3,
        TurnsWhite = 4,
    };

    static constexpr size_t kEffects = 3;
    static constexpr int32_t kNothing = -1;
    static constexpr int32_t kStops = -2; // what goes on: the effect, the sound

    float m_Axes[3][3];
    float m_Place[3];
    int32_t m_Frame;
    int32_t m_bIsSmooth; // up to the next key it does not go straight
    int32_t m_Motion;    // one of those behind the keys
    int32_t m_bLoops;
    int32_t m_Effects[kEffects];
    int32_t m_Vibration;
    int32_t m_Sound;
    Picture m_Picture;
    int32_t m_Area;
    int32_t m_Unknown5C;
    int32_t m_bLeavesFloor;
    int32_t m_Unknown64[3];
    float m_Values[Value_Count];
};

static_assert(offsetof(CpfKey, m_Values) == 0x70);
static_assert(sizeof(CpfKey) == 176);

/** @brief One way; its keys stand behind it, then the number and the names of its motions. */
struct CpfWay
{
    enum class Kind : int32_t
    {
        Camera = 0,
        Actor = 1,
        Place = 2, // nobody goes there: only what begins at its keys
    };

    static constexpr size_t kNameSize = 32;

    Kind m_Kind;
    int32_t m_LookPriority; // above 0 the player looks at whoever goes there
    int32_t m_bIsOnFloor;
    float m_FloorDepth;     // how far up and down that may be
    float m_FloorHeight;    // so far over it
    int32_t m_Target;       // another way: at whoever goes there it looks; -1: none
    float m_TargetOffset[3];
    int32_t m_ActorNumber;  // of an enemy who comes and stays, the script's 1001 (0x1404259C0, read); below 0: somebody for this scene only
    char m_Name[kNameSize]; // of the model, "*PLAYER*", or "*NO*"
    uint8_t m_Unknown48[32];
    int32_t m_KeyCount;
};

static_assert(sizeof(CpfWay) == 0x6C);

/** @brief The name of a motion that the keys of a way speak of by a number. */
struct CpfMotion
{
    int32_t m_Number;
    char m_Name[CpfWay::kNameSize];
};

static_assert(sizeof(CpfMotion) == 36);

/** @brief Ways that somebody goes at the same time. */
struct CpfScene
{
    static constexpr size_t kWays = 12;

    int32_t m_Unknown00;
    float m_Speed;
    int32_t m_Ways[kWays]; // below 0: none
};

static_assert(sizeof(CpfScene) == 56);

/** @brief The ways of a file, checked and taken apart. */
class PathFile
{
public:
    struct Key
    {
        float m_Seconds = 0.0f;
        tp::K_MATH::CMatrix m_Matrix;
        CpfKey m_Data = {};
    };

    struct Way
    {
        CpfWay m_Header = {};
        std::string m_Name; // in small letters
        std::vector<Key> m_Keys;
        std::map<int32_t, std::string> m_Motions;

        /** @brief The time of the last key, in seconds. */
        float GetLength(void) const noexcept { return m_Keys.empty() ? 0.0f : m_Keys.back().m_Seconds; }

        /** @brief The key that counts at a time, and how far it is to the next one, from 0 to 1. 0x140409970 (read). */
        size_t FindKey(float Seconds, float& Share) const noexcept;

        /**
         * @brief Where somebody is between a key and the next one, but for the floor. Straight it is a blend of the two; else the place
         * goes evenly along a curve through the keys. 0x14040A760 (measured in retail's code).
         */
        tp::K_MATH::CMatrix GetMatrix(size_t Key, float Share) const;

        /** @brief One of the numbers of the keys, evenly from one to the next. 0x14040B7A0 (read). */
        float GetValue(size_t Key, float Share, CpfKey::Value Which, float Default) const noexcept;
    };

    PathFile(void) = default;

    /**
     * @brief One that is damaged has no ways.
     * @param Level in small letters: for two of them retail changes single keys of the camera itself
     */
    explicit PathFile(std::span<const uint8_t> File, std::string_view Level = {});

    std::span<const Way> GetWays(void) const noexcept { return m_Ways; }
    std::span<const CpfScene> GetScenes(void) const noexcept { return m_Scenes; }

private:
    static void Mend(Key& Mended, size_t Number, std::string_view Level) noexcept;

    std::vector<Way> m_Ways;
    std::vector<CpfScene> m_Scenes;
};

/** @brief Somebody on a way. 0x14040BD40, 0x14040B550 and 0x14040BD20 (read). */
class PathPlayer
{
public:
    PathPlayer(void) = default;

    /** @brief The way has to stay. */
    PathPlayer(const PathFile::Way& Way, float Speed, bool Loops);

    /** @brief Whether there is a way at all. */
    explicit operator bool(void) const noexcept { return m_pWay != nullptr; }

    void Advance(float Seconds);
    bool IsOver(void) const noexcept { return m_pWay == nullptr || (!m_bLoops && m_Seconds >= m_pWay->GetLength()); }

    /** @brief Whether this step has come to a new key, or the first one has not been seen yet. */
    bool IsAtNewKey(void) const noexcept { return m_bIsAtNewKey; }

    const PathFile::Key* GetKey(void) const noexcept;
    const tp::K_MATH::CMatrix& GetMatrix(void) const noexcept { return m_Matrix; }
    float GetValue(CpfKey::Value Which, float Default) const noexcept;
    float GetSecondsLeft(void) const noexcept { return m_pWay != nullptr ? m_pWay->GetLength() - m_Seconds : 0.0f; }
    void SetSpeed(float Speed) noexcept { m_Speed = Speed; }

private:
    void Look(void);

    const PathFile::Way* m_pWay = nullptr;
    size_t m_Key = 0;
    float m_Seconds = 0.0f;
    float m_Share = 0.0f;
    float m_Speed = 1.0f;
    bool m_bLoops = false;
    bool m_bIsAtNewKey = false;
    tp::K_MATH::CMatrix m_Matrix;
};
