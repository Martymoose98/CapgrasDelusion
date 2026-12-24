#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "game/DissolveBall.h"
#include "game/EventSceneText.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/res/ResourcePack.h"

/**
 * @brief The newer way to write a scene down: nothing but lists of commands, one for each cut. What stands in a text's lines is in these
 * commands then. Their fields were found by comparing each command of all scenes with the XML beside its list (measured; the numbers say
 * with how many); in retail 0x140389F40 (read in part) makes the same rows of them as of the lines of a text.
 */

/** @brief SnAct_EventCutBase, one a cut. 186 compared. */
struct EventCutBase
{
    static constexpr uint32_t kType = 211;

    uint32_t m_Type;
    uint32_t m_Unknown04;
    float m_NearClip;
    uint8_t m_bSortsTranslucent_maybe;
    uint8_t m_Padding13[3];
};

static_assert(sizeof(EventCutBase) == 16);

/** @brief SnAct_EventCutCamera, one a cut. 186 compared. */
struct EventCutCamera
{
    static constexpr uint32_t kType = 212;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_File; // with its ending, .emt
    int32_t m_StartFrame;         // in the file
    int32_t m_EndFrame;
};

static_assert(sizeof(EventCutCamera) == 16);

/** @brief SnAct_EventCutModel: an actor of a cut and all that it does in it. 1,214 compared. */
struct EventCutModel
{
    static constexpr uint32_t kType = 213;

    /** @brief motion_param_ and add_motion_param_. 1,271 and 16 compared. */
    struct Motion
    {
        tp::fnd::RelPtr<char> m_Name;
        float m_Speed_maybe; // 1 in all
        int32_t m_StartFrame;
        float m_OffsetFrame; // of the motion, with which it begins
        uint8_t m_bLoops;
        uint8_t m_Root;      // EventMotion::Root: 1, or 0 for MOVE_TYPE_NONE
        uint8_t m_Padding18[2];
    };

    /** @brief draw_parts_param_. 53 compared. */
    struct Parts
    {
        int32_t m_Number;
        int32_t m_StartFrame_maybe; // 0 in all
        uint8_t m_bIsVisible;
        uint8_t m_Padding9[3];
    };

    /** @brief dissolve_param_. 38 compared. */
    struct Dissolve
    {
        int32_t m_Curve; // CurveManager's, for the radius
        float m_Center[3];
        DissolveLook m_Look;
        uint8_t m_bIsAbsolute; // else from the actor's place
        uint8_t m_Padding73[3];
    };

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Model;
    int32_t m_Group; // of the map's actors, or -1
    int32_t m_StartFrame;
    int32_t m_EndFrame;
    tp::fnd::RelPtr<char> m_PathFile;
    uint8_t m_bSwings;
    uint8_t m_Unknown25;
    uint8_t m_bResetsPhysics;
    uint8_t m_Unknown27[3];
    uint8_t m_bThrowsSpotShadow;
    uint8_t m_Unknown31;
    float m_Scale[3];
    float m_Offset[3];
    float m_Rotation[3]; // degrees
    int32_t m_MotionCount;
    tp::fnd::RelPtr<Motion> m_Motions;
    int32_t m_AddedMotionCount;
    tp::fnd::RelPtr<Motion> m_AddedMotions;
    int32_t m_PartsCount;
    tp::fnd::RelPtr<Parts> m_Parts;
    int32_t m_CurveCount;
    tp::fnd::RelPtr<uint8_t> m_Curves;
    int32_t m_DissolveCount;
    tp::fnd::RelPtr<Dissolve> m_Dissolves;
};

static_assert(sizeof(EventCutModel::Motion) == 20);
static_assert(sizeof(EventCutModel::Parts) == 12);
static_assert(sizeof(EventCutModel::Dissolve) == 76);
static_assert(offsetof(EventCutModel, m_bThrowsSpotShadow) == 30);
static_assert(offsetof(EventCutModel, m_MotionCount) == 68);
static_assert(sizeof(EventCutModel) == 108);

/** @brief SnAct_EventCutEnd: the last cut has it. */
struct EventCutEnd
{
    static constexpr uint32_t kType = 214;
};

/** @brief SnAct_EventCutFade. 27 compared. */
struct EventCutFade
{
    static constexpr uint32_t kType = 217;

    uint32_t m_Type;
    int32_t m_StartFrame;
    int32_t m_EndFrame;
    uint8_t m_bHidesPicture;
    uint8_t m_Colour; // ScreenFade::Colour
    uint8_t m_Padding14[2];
};

static_assert(sizeof(EventCutFade) == 16);

/** @brief SnAct_EventCutFilterCameraBlur. 27, of which a few were compared. */
struct EventCutCameraBlur
{
    static constexpr uint32_t kType = 221;

    uint32_t m_Type;
    float m_Strength;
    float m_Decay;
    int32_t m_StartFrame;
    int32_t m_EndFrame;
};

/** @brief SnAct_EventCutFilterRadialBlur_02: away from a place on the screen. All 6 compared. */
struct EventCutRadialBlur
{
    static constexpr uint32_t kType = 223;

    uint32_t m_Type;
    float m_Place[2];
    float m_Length;
    float m_Strength;
    int32_t m_StartFrame;
    int32_t m_EndFrame;
};

/** @brief SnAct_EventCutFilterDirectionBlur. Both compared, which are switched off by their numbers. */
struct EventCutDirectionBlur
{
    static constexpr uint32_t kType = 224;

    uint32_t m_Type;
    float m_Angle; // degrees in the XML
    float m_Length;
    float m_Strength;
    int32_t m_StartFrame;
    int32_t m_EndFrame;
};

/** @brief SnAct_EventCutSnowRadialBlur. All 15 compared. */
struct EventCutSteadyBlur
{
    static constexpr uint32_t kType = 236;

    uint32_t m_Type;
    float m_StartFrame;
    float m_EndFrame;
    float m_DistancePower;
    float m_Strength;
    float m_Place[2];
    float m_Length;
    tp::fnd::RelPtr<char> m_Curves; // their name, which is empty without
    uint8_t m_bIsDirection;
    uint8_t m_bHasCurves;
    uint8_t m_Padding26[2];
};

static_assert(sizeof(EventCutSteadyBlur) == 40);

/** @brief SnAct_EventCutDrawShader. All 43 compared. */
struct EventCutDrawShader
{
    static constexpr uint32_t kType = 228;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Model;
    int32_t m_ModelNumber;
    int32_t m_StartFrame;
    int32_t m_ChangeFrames;
    float m_ShaderSeconds; // so long ago the time of its shaders began
    uint8_t m_bIsVisible;
    uint8_t m_Padding25[3];
};

static_assert(sizeof(EventCutDrawShader) == 28);

/** @brief SnAct_EventCutBGPartsVisible. 296 compared. */
struct EventCutMapParts
{
    static constexpr uint32_t kType = 226;

    uint32_t m_Type;
    int32_t m_Number; // of the group of parts
    int32_t m_StartFrame;
    uint8_t m_bIsVisible;
    uint8_t m_Padding13[3];
};

static_assert(sizeof(EventCutMapParts) == 16);

/** @brief SnAct_EventCutDrawBGLight. 201 compared. */
struct EventCutMapLights
{
    static constexpr uint32_t kType = 237;
    /**
     * @brief DEFAULT in the XML: no group of the map's, but the lights that the game's own code makes: 0x1403F7090 and +0x1FB0 of CLightMan
     * (read). In ours nobody makes any.
     */
    static constexpr uint8_t kDefaultGroup = 0;

    uint32_t m_Type;
    int32_t m_StartFrame_maybe; // 0 in all
    uint8_t m_Group;            // CLightMan's
    uint8_t m_bIsOn;
    uint8_t m_Padding10[2];
};

static_assert(sizeof(EventCutMapLights) == 12);

/** @brief SnAct_EventCutDrawWhiteBook: beside whom the book flies, from the beginning of the cut on. 4 compared. */
struct EventCutBook
{
    static constexpr uint32_t kType = 239;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Model; // nothing else is ever given, and so nothing else is known
};

/** @brief SnAct_EventCutPadViveration. In 0x140397930, at 0x14039B305 (read). */
struct EventCutPadShake
{
    static constexpr uint32_t kType = 229;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Name;
    int32_t m_StartFrame;
};

/** @brief SnAct_EventObjectMessage: OBJ_MESSAGE of the text. */
struct EventObjectMessage
{
    static constexpr uint32_t kType = 232;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Model;
    int32_t m_Number;
    int32_t m_StartFrame;
    int32_t m_Message;
    int32_t m_Value;
};

static_assert(sizeof(EventObjectMessage) == 24);

/** @brief Puts an actor behind those that a cut has already, with its motions and its parts. */
void AddEventModel(const EventCutModel& Source, EventBlock& Block);

/** @brief The name of a model as the actors of a scene go by it, in small letters. */
std::string GetEventModelName(const tp::fnd::RelPtr<char>& Source);

/** @brief The cuts of a scene that has no text, with nothing in them yet but their cameras: "cut_01" and so on, as many as have one. */
EventSceneText ReadEventSceneLists(const tp::res::ResourcePack& Pack);
