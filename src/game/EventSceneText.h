#pragma once

#include <cstdint>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

#include "game/DissolveBall.h"
#include "libtp/math/KMath.h"

/** @brief A line of an event.scrl in its words: what it is about, and then its values. */
class EventSceneLine
{
public:
    /** @brief Words are parted by spaces, tabs, = , ( ) ; and quotes, several of them count as one. 0x140393260 (read). */
    explicit EventSceneLine(const std::string& Line);

    bool IsEmpty(void) const noexcept { return m_Words.empty(); }
    const std::string& GetKey(void) const noexcept { return m_Words.front(); }
    size_t GetCount(void) const noexcept { return m_Words.size() - 1; }

    /** @brief A value, or an empty text for one that is not there. */
    const char* GetText(size_t Index) const noexcept { return Index + 1 < m_Words.size() ? m_Words[Index + 1].c_str() : ""; }

    /** @brief 0x14039D770 (read). @param Default for one that is not there, or no number */
    float GetFloat(size_t Index, float Default = 0.0f) const noexcept;

    /** @brief 0x1400D5D80 (read): in tens, or in sixteens with 0x in front. */
    int32_t GetInt(size_t Index, int32_t Default = 0) const noexcept;

    /** @brief A time: frames in the file, seconds in the game. */
    float GetSeconds(size_t Index) const noexcept;

private:
    std::vector<std::string> m_Words;
};

/** @brief Where something stands that a scene moves: OFFSET, ROTATE and SCALE. */
struct EventPlace
{
    tp::K_MATH::CVector m_Offset; // +0x10
    tp::K_MATH::CVector m_Angles; // +0x20, radians
    tp::K_MATH::CVector m_Scale = { 1.0f, 1.0f, 1.0f }; // +0x30

    /** @brief Without the scale. 0x140393160 (read). */
    tp::K_MATH::CMatrix GetMatrix(void) const noexcept;
};

/** @brief The camera of a cut. */
struct EventCamera
{
    std::string m_File; // without its ending
    double m_Start = 0.0;  // seconds in the file, +0x48 of the cut
    double m_Length = 0.0; // +0x50
    EventPlace m_Place;    // +0xB0: all of it is moved by that
};

/** @brief Light and picture change to those of an area. 80 bytes in retail. */
struct EventAreaChange
{
    float m_Start = 0.0f;      // +0x40
    float m_Seconds = 0.0f;    // +0x44, that it takes
    uint32_t m_Number = 0;     // +0x48
    uint32_t m_WindNumber = 0; // +0x4C
};

/**
 * @brief The same change in the lists beside the text: EventAreaParam. Its places in the file are from 290 of them, compared with the XML
 * beside each list (measured).
 */
struct EventAreaParam
{
    static constexpr uint32_t kType = 215;

    uint32_t m_Type;
    int32_t m_Number; // as in the text: below 0 it is one of the map
    int32_t m_StartFrame;
    int32_t m_ChangeFrames;
};

static_assert(sizeof(EventAreaParam) == 16);

/** @brief Numbers from 0 on are the scene's own areas, those below 0 the map's. The case 24 of 0x140378370 (read). */
uint32_t GetEventAreaNumber(int32_t Number) noexcept;

/** @brief FADE_IN and FADE_OUT. */
struct EventFade
{
    int32_t m_Colour = 0;
    bool m_bShowsPicture = false;
    float m_Start = 0.0f;
    float m_End = 0.0f;
};

/** @brief CAMERA_BLUR, RADIAL_BLUR, DIRECTION_BLUR and CROSS_FADE, and the commands for them: a blur of the whole picture. */
struct EventBlur
{
    /** @brief +0x48 in retail. 5 is the diffusion filter, for which no scene asks (measured). */
    enum class Kind : int32_t
    {
        Camera = 1,
        Radial = 2,
        CrossFade = 3,
        Direction = 4,
        Steady = 6, // as long as it is there it is told anew in every frame, along curves if it has some
    };

    Kind m_Kind = Kind::Camera;
    float m_Start = 0.0f; // seconds
    float m_End = 0.0f;
    bool m_bIsOnScreen = false;  // +0x4C
    bool m_bIsDirection = false; // likewise, of a steady one
    tp::K_MATH::CVector m_Place; // in the world, or on the screen from 0 to 1
    float m_Angle = 0.0f;        // degrees (inferred; it is 0 in all)
    float m_Length = 0.0f;
    float m_Strength = 0.0f;
    float m_Decay = 0.0f; // of the camera's
    float m_DistancePower = 1.0f;
    std::string m_Curves; // their name in event_curve.bxon
};

/** @brief An actor of a cut: a line that begins with the name of its model. 368 bytes in retail. */
struct EventModel
{
    std::string m_Name;     // of the model, in small letters
    int32_t m_Number = 0;   // of those with that name in this cut, in the order of their lines
    std::string m_Motion;   // which it plays from the beginning of the cut on, if there is one of that name
    std::string m_PathFile; // an animation that moves it; empty: none
    float m_PathStart = 0.0f;
    int32_t m_Group = -1;   // for one of a group of the map's actors
    bool m_bSwings = true;  // +0x94, its hair and cloth: CHARA_BONE_EXEC
    bool m_bThrowsLampShadow = false; // +0x9C
    EventPlace m_Place;     // +0x10
};

/** @brief What the lines about an actor have in common: whom they mean. */
struct EventActorLine
{
    std::string m_Model;
    int32_t m_Number = 0;

    bool IsFor(const std::string& Model, int32_t Number) const noexcept { return m_Number == Number && m_Model == Model; }
};

/** @brief MOTION and ADD_MOTION. 96 bytes in retail. */
struct EventMotion : EventActorLine
{
    /** @brief Where the actor stands from then on. +0x5C. */
    enum class Root : int32_t
    {
        Stays = 0,
        AtFirstSample = 1,  // of the motion
        WhereItWas = 2,     // before the scene
        Moves = 3,          // with the motion
        MovesFromFirst = 4, // both 1 and 3
    };

    std::string m_Motion;
    bool m_bIsAdded = false;     // on top of the other one: +0x52 is its channel
    float m_BlendSeconds = 0.0f; // +0x4C
    bool m_bLoops = false;       // +0x5D
    float m_Start = 0.0f;        // +0x48, seconds
    float m_Speed = 1.0f;        // +0x54
    float m_Frame = 0.0f;        // +0x58, of the motion, with which it begins
    Root m_Root = Root::Stays;
};

/** @brief DRAW and DRAW_PARTS: an actor, or a part of it, is seen from a frame on, or not any more. */
struct EventShow : EventActorLine
{
    static constexpr int32_t kWhole = -1;

    int32_t m_Parts = kWhole; // or the number of a group of parts
    bool m_bIsOn = false;
    float m_Frame = 0.0f;
};

/** @brief EFFECT and G_EFFECT. 240 bytes in retail. */
struct EventEffect
{
    std::string m_Name;         // for one that has no number; only in the lists beside the text
    int32_t m_Number = 0;       // +0x94
    int32_t m_Index = 0;        // +0x96, of those with one number, for DRAW_EFFECT
    std::string m_PathFile;     // an animation that moves it; empty: none
    float m_PathOffset = 0.0f;  // seconds; the animation is so much further on
    std::string m_Model;        // +0xA8, of an actor that it goes with; empty: none
    int32_t m_ModelNumber = 0;
    int32_t m_Part = 0;         // +0xB0, the place on that model; one that it does not have, and the actor's own counts
    tp::K_MATH::CVector m_Point; // +0x80, where it stands without either of them
    float m_Start = 0.0f;       // +0x98
    float m_End = 0.0f;         // +0x9C
    EventPlace m_Place;
};

/** @brief SCREEN: a written card lies over the picture. */
struct EventCard
{
    std::string m_Name;
    float m_Start = 0.0f; // +0x40
    float m_End = 0.0f;   // +0x44
};

/** @brief Something of the map or of the scene is seen from a frame on, or not any more. In retail with DRAW, by a kind at +0x4F. */
struct EventSwitch
{
    enum class Kind : uint8_t
    {
        Effect,    // DRAW_EFFECT: one of this block's, by its number and its index
        LampGroup, // of the map: EventCutDrawBGLight
        MapParts,  // a group of parts of the map's meshes: EventCutBGPartsVisible
    };

    Kind m_Kind = Kind::Effect;
    int32_t m_Number = 0; // +0x4C
    int32_t m_Index = 0;
    bool m_bIsOn = false; // +0x4E
    float m_Frame = 0.0f; // +0x48
};

/** @brief DRAW_WHITE_BOOK: the book of the game comes and flies beside somebody of the scene. */
struct EventBook : EventActorLine
{
    enum class Place : int32_t
    {
        Left = 0,
        Above = 1,
        Right = 2,
    };

    float m_Start = 0.0f;                // seconds; +0x48
    Place m_Place = Place::Left;         // +0x4C
    bool m_bWithEffect = false;          // +0x4E
    std::optional<bool> m_OnlyPresence;  // +0x58 and +0x59: it is only there, or not any more, and stays with whom it was
};

/** @brief OBJ_MESSAGE: something that an actor is told, as scripts and other actors tell it: mostly to those who fight in the map. */
struct EventMessage : EventActorLine
{
    float m_Frame = 0.0f;
    int32_t m_Message = 0;
    int32_t m_Value = 0;
    int32_t m_Count = 0; // only lines of the text have it
};

/** @brief The pad shakes, by the name of a row. Only lists have it. */
struct EventPadShake
{
    std::string m_Name;
    float m_Frame = 0.0f;
};

/**
 * @brief TIME_CURVE, CAMERA_BLUR_CURVE and APP_VALUE_CURVE: from one frame of the cut to another a number goes along the curve of a file.
 */
struct EventCurveLine
{
    enum class Kind : uint8_t
    {
        Time,       // how fast the scene goes
        CameraBlur, // how strong the blur is that the camera leaves; a line CAMERA_BLUR has begun it
        ColorAlpha, // how much of somebody is to be seen. The dark hands, which alone have it, are of rs_perfect_diffuse, whose shaders do
                    // not know gAppAlpha (measured): it changes nothing to be seen in retail either
    };

    Kind m_Kind = Kind::Time;
    std::string m_File; // without its ending
    float m_FirstFrame = 0.0f;
    float m_LastFrame = 0.0f;
    EventActorLine m_Actor; // only for the last kind

    bool IsAt(float Frame) const noexcept { return Frame >= m_FirstFrame && Frame <= m_LastFrame; }
};

/** @brief Somebody becomes visible or vanishes within a time, and their shaders begin at a moment of their own. Only lists have it. */
struct EventShader : EventActorLine
{
    float m_StartFrame = 0.0f;    // +0x48
    float m_ChangeFrames = 0.0f;  // +0x50, 0 for at once
    float m_ShaderSeconds = 0.0f; // +0x54, how long ago they began; below 0 they go on
    bool m_bIsVisible = true;     // +0x4E
};

/** @brief Somebody dissolves in a ball whose radius goes by a curve. 88 bytes in retail; only lists have it. */
struct EventDissolve : EventActorLine
{
    int32_t m_Curve = -1;       // +0x08, CurveManager's
    bool m_bIsAbsolute = false; // +0x0C, else the ball counts from the actor's place
    DissolveBall m_Ball;        // without its radius
};

/** @brief What happens in a cut, or in the whole scene. 0x2D10 bytes in retail; the parts that are built. */
struct EventBlock
{
    EventCamera m_Camera;
    std::vector<EventAreaChange> m_Areas; // at most 64, +0x2280
    std::vector<EventFade> m_Fades;
    std::vector<EventBlur> m_Blurs; // +0xC00
    std::vector<EventEffect> m_Effects; // at most 128, +0x600
    std::vector<EventCard> m_Cards;     // +0x2500
    std::vector<EventModel> m_Models;   // at most 160, +0x100
    std::vector<EventMotion> m_Motions; // at most 128, +0x1E00
    std::vector<EventShow> m_Shows;     // at most 128, +0xE00
    std::vector<EventSwitch> m_Switches; // among those
    std::vector<EventBook> m_Books;      // and these
    std::vector<EventMessage> m_Messages;
    std::vector<EventCurveLine> m_CurveLines;
    std::vector<EventPadShake> m_PadShakes;
    std::vector<EventShader> m_Shaders;  // and these
    std::vector<EventDissolve> m_Dissolves; // +0x2680
    float m_NearClip = 0.0f;    // +0x80
    float m_EffectSpeed = 1.0f; // +0x90
    bool m_bIsLast = false;     // +0x84: END_CUT
    double m_Beginning = 0.0;   // +0x58: when it begins in the scene, in seconds
};

/** @brief The timeline of a scene. */
struct EventSceneText
{
    EventBlock m_Scene; // for all of it, with the times of the scene
    std::vector<EventBlock> m_Cuts;
    float m_Length = 0.0f; // all cuts together, in seconds
    std::set<std::string> m_UnbuiltLines; // keys of lines that nothing is made of yet
};

/** @brief Reads an event.scrl. 0x140394260 and 0x140380470 for the lines, 0x140378370 for what they become (read). */
EventSceneText ReadEventSceneText(std::span<const uint8_t> File);
