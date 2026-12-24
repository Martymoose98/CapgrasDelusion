#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <unordered_map>

#include "game/BookSpec.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/fwk/ActionCommandExecutor.h"
#include "libtp/xon/Bxon.h"

namespace snow
{

class ActorActionBody;

/**
 * @brief The commands of the action files that are built. Their numbers are their places in the table that 0x140696390 fills. Where retail
 * has a class for what a command leaves behind, the name is the one from its type information; the others are ours.
 */
namespace command
{

/** @brief Carries out one of the lists of the files. 0x14006A500 (read). */
struct CallList
{
    static constexpr uint32_t kType = 7;

    uint32_t m_Type;
    tp::xon::hash_utf8_ptr m_List;
};

/** @brief Stays at the command for good: the action ends when another one begins. 0x140677C30 (read). */
struct WaitForever
{
    static constexpr uint32_t kType = 16;

    uint32_t m_Type;
};

/** @brief Begins its own list once more. 0x14006A4A0 (read). */
struct RestartList
{
    static constexpr uint32_t kType = 15;

    uint32_t m_Type;
};

/** @brief Waits for so long, from here on. 0x14067F3F0 (read). */
struct WaitFromHere
{
    static constexpr uint32_t kType = 17;

    uint32_t m_Type;
    int32_t m_Frames;
};

/** @brief Waits until the list goes on for so long. 0x14067F3A0 (read). */
struct WaitTime
{
    static constexpr uint32_t kType = 18;

    uint32_t m_Type;
    int32_t m_Frames;
};

/** @brief By who is played: PlayerSeed::m_Kind. 0x140679550 (read). */
struct CallListByPlayer
{
    static constexpr uint32_t kType = 20;
    static constexpr uint32_t kPlayers = 5;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Lists[kPlayers];
};

/** @brief By the weapon that is chosen, whether in the hand or on the back. 0x140679D00 (read). */
struct CallListByWeaponKind
{
    static constexpr uint32_t kType = 21;
    static constexpr uint32_t kWeapons = 3;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Lists[kWeapons];
};

/** @brief By the very weapon that is chosen, and another list for all that are not named. 0x140679CA0 and 0x14069A700 (read). */
struct CallListByWeaponNumber
{
    static constexpr uint32_t kType = 23;

    struct Entry
    {
        tp::fnd::RelPtr<char> m_List;
        int32_t m_Weapon;
    };

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Default;
    uint32_t m_Count;
    tp::fnd::RelPtr<Entry> m_Entries;
};

/** @brief One of some by chance, each as often as its share of all weights. 0x140679690 and 0x140699D50 (read). */
struct CallListByChance
{
    static constexpr uint32_t kType = 47;

    struct Entry
    {
        tp::fnd::RelPtr<char> m_List;
        float m_Weight; // 0 or less: never
    };

    uint32_t m_Type;
    uint32_t m_Count;
    tp::fnd::RelPtr<Entry> m_Entries;
};

/** @brief By whether there is a fight, or an enemy near by: BattleStatus. 0x140678D50 (read). */
struct CallListByBattle
{
    static constexpr uint32_t kType = 26;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_None;
    tp::fnd::RelPtr<char> m_Near;
    tp::fnd::RelPtr<char> m_Battle;
};

/** @brief By the first flag of the game that is on, or else another one. 0x140679170 with 0x140698BA0 (read). */
struct CallListByFlag
{
    static constexpr uint32_t kType = 45;

    struct Entry
    {
        tp::fnd::RelPtr<char> m_List;
        int32_t m_Flag;
        uint8_t m_bOfNewVersion; // a GameProgress::Set
        uint8_t m_Filler[3];
    };

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Otherwise;
    int32_t m_Count;
    tp::fnd::RelPtr<Entry> m_Entries;
};

static_assert(sizeof(CallListByFlag::Entry) == 12);

/** @brief By whether the weapon may be drawn and put away by itself; a script may forbid it. 0x140678EF0 (read). */
struct CallListByMayDraw
{
    static constexpr uint32_t kType = 27;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_MayDraw;
    tp::fnd::RelPtr<char> m_MayNot;
};

/** @brief By how long the character has stood, walked or run like now, while it does nothing else. 0x140678C70 (read). */
struct CallListByModeTime
{
    static constexpr uint32_t kType = 29;

    uint32_t m_Type;
    float m_Seconds;
    tp::fnd::RelPtr<char> m_Later;
    tp::fnd::RelPtr<char> m_Before;
};

/** @brief 0x140679BA0 (read). */
struct CallListByArmed
{
    static constexpr uint32_t kType = 22;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Unarmed;
    tp::fnd::RelPtr<char> m_Armed;
};

/** @brief The weapon in the hand: nothing, sword, large sword, spear. 0x140679DD0 (read). */
struct CallListByWeapon
{
    static constexpr uint32_t kType = 24;
    static constexpr uint32_t kHands = 4;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Lists[kHands];
};

/** @brief By where the stick points, seen from the character. 0x140699000 (read). */
struct CallListByDirection
{
    static constexpr uint32_t kType = 32;

    /** @brief Which of the four count. */
    enum class Choice : uint8_t
    {
        Nearest = 0,
        FrontBack = 1,
        LeftRight = 2,
        FrontOrSide = 3, // in front, or else to the left or to the right
        BackOrSide = 4,  // as written in retail: behind, or else to the left or to the right
    };

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Front;
    tp::fnd::RelPtr<char> m_Back;
    tp::fnd::RelPtr<char> m_Left;
    tp::fnd::RelPtr<char> m_Right;
    tp::fnd::RelPtr<char> m_None; // for a stick that is let go
    float m_StickLength;
    Choice m_Choice;
};

/** @brief While a script leads the player, by ScriptAction::m_SpeedMode: 1 has the second list. 0x140679940 (read). */
struct CallListByScript
{
    static constexpr uint32_t kType = 41;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_ByScript[2];
    tp::fnd::RelPtr<char> m_Free;
};

/** @brief By the map. 0x14069A130 (read). */
struct CallListByMap
{
    static constexpr uint32_t kType = 43;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Default;
    uint32_t m_Count;
    tp::fnd::RelPtr<uint8_t> m_Maps; // a name and a map's number each
};

/** @brief The list that an earlier command has left for a message, or else another. 0x1406796F0 and 0x140699ED0 (read). */
struct CallListByMessage
{
    static constexpr uint32_t kType = 48;              // left by this state
    static constexpr uint32_t kTypeOfStateBefore = 49; // left by the one before

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Message;
    tp::fnd::RelPtr<char> m_Default;
    uint8_t m_bForget;
};

/** @brief Leaves a list for a message, or takes it back when none is named. 0x14069CBF0 and 0x14067E180 (read). */
struct ReserveCallCommandList
{
    static constexpr uint32_t kType = 50;
    static constexpr uint32_t kTypeForNextState = 51;

    enum class Scope : uint8_t
    {
        Action = 0, // gone when the next action begins
        State = 1,  // gone with the state
    };

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Message;
    tp::fnd::RelPtr<char> m_List;
    uint8_t m_bReplace;
    Scope m_Scope;
};

/** @brief Plays one of three motions, by the weapon that is chosen. 0x14067C960 (read). */
struct PlayMotionByWeaponKind
{
    static constexpr uint32_t kType = 53;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Motions[CallListByWeaponKind::kWeapons];
    float m_StartFrame;
    float m_BlendFrames;
    float m_BlendCurve;
    uint8_t m_Loop;
};

/** @brief Plays a motion. 0x14067C4E0 (read). */
struct PlayMotion
{
    static constexpr uint32_t kType = 52;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Motion;
    float m_StartFrame;
    float m_BlendFrames;
    float m_BlendCurve;
    uint8_t m_Loop; // 0: as the motion says
};

/** @brief A gesture, by where the one stands whom the player talks with. 0x14067F150 with 0x14069DB30 (read). */
struct PlayMotionByPartner
{
    static constexpr uint32_t kType = 58;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Front;
    tp::fnd::RelPtr<char> m_Left;  // more than m_LeftDegrees to the left
    tp::fnd::RelPtr<char> m_Right; // less than m_RightDegrees, which is below 0
    float m_LeftDegrees;
    float m_RightDegrees;
    float m_StartFrame;
    float m_BlendFrames;
    float m_BlendCurve;
    uint8_t m_Loop; // 0: as the motion says, 1: again and again
};

/** @brief Plays one of four motions, by the weapon in the hand. 0x14067CAE0, 0x14069BBF0 and 0x140677870 (read). */
struct PlayMotionByWeapon
{
    static constexpr uint32_t kType = 55;
    static constexpr uint32_t kHands = 4;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Motions[kHands];
    float m_StartFrame;
    float m_BlendFrames;
    float m_BlendCurve;
    uint8_t m_Loop; // 0: as the motion says
};

/** @brief A motion and how it is played: 20 bytes that two commands share. */
struct MotionChoice
{
    tp::fnd::RelPtr<char> m_Motion;
    float m_Speed;
    float m_StartFrame;
    float m_BlendFrames;
    float m_BlendCurve;
};

/** @brief Plays the motion that a ReserveMotion has left under a name, or else its own. 0x14067C630 (read). */
struct PlayReservedMotion
{
    static constexpr uint32_t kType = 56;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Name; // "rotate"
    MotionChoice m_Otherwise;     // +0x08
    uint8_t m_bForgets;           // +0x1C, the one that was left
    uint8_t m_Loop;               // 0: as the motion says; no action says anything else
};

/** @brief Leaves a motion under a name, for this action or the state. 0x14067E310 with 0x14069CD40 (read). */
struct ReserveMotion
{
    static constexpr uint32_t kType = 63;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Name; // without one the motion's own
    MotionChoice m_Choice;        // without a motion the one that was left goes
    uint8_t m_bReplaces;          // +0x1C, else the first one stays
    uint8_t m_Loop;
    uint8_t m_Scope; // +0x1E: 0 the action, 1 the state
};

static_assert(offsetof(PlayReservedMotion, m_bForgets) == 28);
static_assert(offsetof(ReserveMotion, m_Scope) == 30);

/** @brief How the body turns while the action goes on. 0x1406783A0 (read), class name from RTTI. */
struct BodyRotateType
{
    static constexpr uint32_t kType = 93;

    uint32_t m_Type;
    uint8_t m_Turn; // a BodyTurn
};

/** @brief By where the body looks, seen by the camera. 0x1406793D0 with 0x140698CF0 (read). */
struct CallListByCamera
{
    static constexpr uint32_t kType = 30;
    static constexpr size_t kSides = 4;

    enum class Mode : uint8_t
    {
        Nearest = 0,
        FrontOrBack = 1,
        LeftOrRight = 2,
        FrontOrSides = 3,
        BackOrSides = 4,
    };

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Lists[kSides]; // away from the camera, towards it, to its left, to its right
    Mode m_Mode;
};

/** @brief How fast the motions go. 0x14067CCB0 and 0x140565E40 (read). */
struct MotionSpeed
{
    static constexpr uint32_t kType = 60;

    uint32_t m_Type;
    float m_Speed;
};

/** @brief How the first motion of the next action blends in, by that action's name. 0x14067CB40 and 0x140669320 (read). */
struct SetBlends
{
    static constexpr uint32_t kType = 62;

    struct Entry
    {
        tp::xon::hash_utf8_ptr m_Action; // with an empty name for all the others
        float m_BlendFrames;
        float m_BlendCurve;
        tp::fnd::RelPtr<char> m_Motion; // only for this one, or
        uint8_t m_bNotThatMotion;       // only for others
        uint8_t m_Filler[3];
    };

    uint32_t m_Type;
    uint32_t m_Count;
    tp::fnd::RelPtr<Entry> m_Entries;
};

static_assert(sizeof(SetBlends::Entry) == 24);

/** @brief Waits for a frame of the motion, or its end. 0x14067F620 (read). */
struct WaitForFrame
{
    static constexpr uint32_t kType = 67;

    uint32_t m_Type;
    float m_Frame;
};

/** @brief The same with a frame for each kind of weapon. 0x14067F7A0 (read). */
struct WaitForFrameByWeaponKind
{
    static constexpr uint32_t kType = 68;

    uint32_t m_Type;
    float m_Frames[CallListByWeaponKind::kWeapons];
};

/** @brief Waits until so many frames are left of the motion; 0 for its end. 0x14067F500 (read). */
struct WaitForMotionEnd
{
    static constexpr uint32_t kType = 72;

    uint32_t m_Type;
    float m_FramesBefore;
};

/** @brief 0x14067FA00 (read). */
struct WaitForBlend
{
    static constexpr uint32_t kType = 73;

    uint32_t m_Type;
};

/** @brief How far the motion itself takes the character along: none of it unless an action says so. 0x14067CBD0 (read). */
struct MotionNALL
{
    static constexpr uint32_t kType = 74;

    enum class Part : uint8_t
    {
        Way = 0,
        Turn = 1,
    };

    uint32_t m_Type;
    float m_Rate;
    Part m_Part;
    uint8_t m_bAlongStick; // the way of the motion, but where the stick points
};

/** @brief How fast the actor goes up from now on. Class name from RTTI; 0x14067F200, 0x140562550 and 0x140556320 (read). */
struct VerticalSpeed
{
    static constexpr uint32_t kType = 95;

    uint32_t m_Type;
    float m_Speed;        // metres a second; the blows in the air have 0
    int32_t m_Frames;     // it is held for so long, 60 a second; 0: only given once
    uint8_t m_bOnlyInAir;
};

/** @brief A factor for the numbers of RunnerSpec. 0x14067EEC0 (read). */
struct SpeedControl
{
    static constexpr uint32_t kType = 82;
    static constexpr uint8_t kKinds = 7;

    uint32_t m_Type;
    float m_Factor;
    uint8_t m_Kind;    // Rate::TopSpeed and the ones after it
    uint8_t m_bAtOnce; // of the top speed: faster is not braked but stopped
};

/** @brief What the speed goes by: a SpeedDirection. 0x14067EA90 (read). */
struct RunnerMoveType
{
    static constexpr uint32_t kType = 91;

    uint32_t m_Type;
    uint8_t m_Direction;
    uint8_t m_bOnGround;
    uint8_t m_bInAir;
};

/** @brief The stick's direction as the action wants it, by where the body looks. Class name from RTTI; 0x14067BA10, 0x140560720 (read). */
struct ForceInputDirection
{
    static constexpr uint32_t kType = 87;

    uint32_t m_Type;
    float m_Angle; // radians
    float m_Length;
    uint8_t m_bIsOn;             // until the action is over, or a command with a 0 here
    uint8_t m_bOnlyWithoutStick; // the player's own direction goes first
    uint8_t m_bMovesAtOnce;      // of the one with the 0: what the stick asks for next counts as if it had for a second
};

/** @brief Pushes the body along, and the push fades. Class name from RTTI; 0x140562460 (read). The part that both of them share. */
struct OuterPower
{
    enum class Scope : uint8_t
    {
        Action = 0,
        State = 1,
        None = 2, // it only fades
    };

    uint32_t m_Type;
    float m_Speed; // metres in a thirtieth of a second
    float m_Rate;  // the share of it that goes in the same time
    uint8_t m_bReplaces;
    Scope m_Scope;
};

/** @brief By an angle to where it looks. 0x14067D3E0 (read). */
struct OuterPowerByAngle : OuterPower
{
    static constexpr uint32_t kType = 97;
    static constexpr uint32_t kSameType = 99; // the same handler

    float m_Angle; // +16, radians
};

/** @brief Towards the target, or ahead when there is none. 0x14067DA60 (read). */
struct OuterPowerToTarget : OuterPower
{
    static constexpr uint32_t kType = 101;

    uint8_t m_bLevel; // +16, whatever the heights are
};

static_assert(sizeof(OuterPower) == 16);

/**
 * @brief From now on the actor stands and walks again while the state goes on, with actions of its own if there are any: "guard_stay"
 * instead of "stay". 0x14067CFD0 and 0x140670240 (read).
 */
struct ModeActions
{
    static constexpr uint32_t kType = 75;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Prefix; // "guard"
    float m_BlendFrames;            // from the one layer of motions to the other
    uint8_t m_BodyUse;              // a BodyUse
    uint8_t m_bGoesOn;              // the action that is on does not begin again
    uint8_t m_Filler[2];
};

static_assert(sizeof(ModeActions) == 16);

/** @brief Walks, runs or dashes whatever the stick says. 0x14067BBF0 (read). */
struct ForceMoveType
{
    static constexpr uint32_t kType = 92;

    uint32_t m_Type;
    uint8_t m_MoveType; // a MoveSetting
};

/** @brief Whether the head may turn during the action. Class name from RTTI; 0x14067D160 (read). */
struct NeckRotationActive
{
    static constexpr uint32_t kType = 114;

    uint32_t m_Type;
    uint8_t m_bActive;
    uint8_t m_bAtOnce;
    uint8_t m_Scope;
};

/** @brief How fast it turns. Class name from RTTI; 0x14067D240 (read). */
struct NeckRotationSpeedRate
{
    static constexpr uint32_t kType = 115;

    uint32_t m_Type;
    float m_Rate;
    uint8_t m_Scope;
};

/** @brief By whether the actor keeps an eye on somebody whom the player has chosen. 0x140679260 (read). */
struct CallListByLockOn
{
    static constexpr uint32_t kType = 36;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Locked;
    tp::fnd::RelPtr<char> m_Not;
};

/** @brief By the colour over the picture, with which a map comes and goes. 0x140679070 (read). */
struct CallListByFade
{
    static constexpr uint32_t kType = 44;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Clear; // and on the way to being covered in part
    tp::fnd::RelPtr<char> m_Covered;
    tp::fnd::RelPtr<char> m_Covers;
    tp::fnd::RelPtr<char> m_Clears;
};

/** @brief By whether the book is there and has learned any magic. 0x140679FE0 (read). */
struct CallListByMagic
{
    static constexpr uint32_t kType = 39;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_WithMagic;
    tp::fnd::RelPtr<char> m_Without;
};

/** @brief By the side on which the book is; it goes by the last one, also when there is none to be seen. 0x14067A0B0 (read). */
struct CallListBySideOfBook
{
    static constexpr uint32_t kType = 40;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Left; // and for one that has not chosen yet
    tp::fnd::RelPtr<char> m_Right;
    tp::fnd::RelPtr<char> m_Above;
};

/** @brief Whether the head turns to the book. Class name from RTTI; 0x14067D310 (read). */
struct NeckRotationToWhiteBook
{
    static constexpr uint32_t kType = 116;

    uint32_t m_Type;
    uint8_t m_bActive;
    uint8_t m_Scope;
};

/** @brief A motion of the book's, while an action leads it. 0x140678820 (read). */
struct PlayMotionOfBook
{
    static constexpr uint32_t kType = 165;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Motion;
    float m_Speed;
    float m_StartFrame;
    float m_BlendFrames;
    uint8_t m_bLoops;
    uint8_t m_bOnlyIfOther;
};

/** @brief Waits for a frame of that motion, or with the other number for its end. 0x140678B80 and 0x140678B10 (read). */
struct WaitForMotionOfBook
{
    static constexpr uint32_t kType = 166;
    static constexpr uint32_t kTypeForEnd = 167;

    uint32_t m_Type;
    float m_Frame;
};

/** @brief Leads the book to a place by the player, turned by some angles. Class name from RTTI; 0x140678700 (read). */
struct BookForceChaseParam
{
    static constexpr uint32_t kType = 168;
    static constexpr uint32_t kTypeOfEnd = 169; // and no longer: 0x140698970 (read)

    uint32_t m_Type;
    float m_Angles[3]; // radians, about x first, then y, then z
    float m_Unknown10;
    uint8_t m_Scope;
    uint8_t m_Filler[3];
    BookLocation m_Location;
};

static_assert(sizeof(BookForceChaseParam) == 80);

/** @brief Which side the book is on. Class name from RTTI; 0x140678790 (read). */
struct BookLocationType
{
    static constexpr uint32_t kType = 170;
    static constexpr uint8_t kForGood = 2;

    uint32_t m_Type;
    uint8_t m_Side; // ActorWhiteBook::Side
    uint8_t m_bGoesBack;
    uint8_t m_Scope;
};

/** @brief The book goes with its place along three axes more or less. Class name from RTTI; 0x140678480 and 0x140560F90 (read). */
struct BookDeltaLimitAxis
{
    static constexpr uint32_t kType = 171;

    /** @brief Whose the axes are. */
    enum class Axes : uint8_t
    {
        Book = 0,
        Place = 1,
        Player = 2,
        Camera = 3,
    };

    uint32_t m_Type;
    float m_Rates[3];
    Axes m_Axes;
    uint8_t m_Unknown11;
    uint8_t m_Scope;
};

/** @brief How much of the motion a swinging joint keeps. Class name from RTTI; 0x14067EB70 (read). */
struct SetBonePhysicsRate
{
    static constexpr uint32_t kType = 118;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Joint;
    float m_MotionShare; // 0 swings freely, 1 does not swing
    float m_Seconds;
    uint8_t m_Scope; // ActorActionModel::Scope
};

/** @brief Other bones for the weapon while the action lasts. Class name from RTTI; 0x14067AE90 (read). */
struct ChangeWeaponAttach
{
    static constexpr uint32_t kType = 121;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Away;
    tp::fnd::RelPtr<char> m_InHand;
};

/** @brief The face, until the action is over. Class name from RTTI; 0x140677C50, 0x140565090, its end 0x140556E20 (read). */
struct ActionFacialType
{
    static constexpr uint32_t kType = 123;

    uint32_t m_Type;
    float m_BlendFrames;
    float m_StartFrame; // below 0: the first
    int32_t m_Choice;   // which of two motions, below 0 any
    uint8_t m_Look;     // ActorFace::Look
};

/** @brief The last pictures shine through while the body moves fast. Class name from RTTI; 0x14067A5E0, its end 0x140553CC0 (read). */
struct CameraBlur
{
    static constexpr uint32_t kType = 149;
    static constexpr uint8_t kForGood = 2;

    uint32_t m_Type;
    float m_Seconds; // before it gets less
    float m_Strength;
    float m_Decay;
    uint8_t m_Scope; // ActorActionModel::Scope: it ends with that, or goes on
};

/** @brief The part that all commands about a layer of the camera share. 0x140564AD0 (read). */
struct CameraLayer
{
    enum class Scope : uint8_t
    {
        Action = 0,
        State = 1,
    };

    struct Way
    {
        float m_Seconds;
        float m_Curve;
        float m_HandOver;
        float m_Rate;
        uint8_t m_bByRate; // 1, else in time
    };

    uint32_t m_Type;
    uint8_t m_bStarts; // or goes back
    Scope m_Scope;
    uint8_t m_bNewWayBack;
    Way m_In;   // +8
    Way m_Back; // +28
};

/** @brief How much it sees. Class name from RTTI; 0x140563A30 (read). */
struct CameraFov : CameraLayer
{
    static constexpr uint32_t kType = 191;

    float m_Degrees;
    uint8_t m_bAdds;
    uint8_t m_bEndsByHand; // as soon as the player turns the camera
};

/** @brief So much further away. Class name from RTTI; 0x1405637B0 (read). */
struct CameraDistanceOffset : CameraLayer
{
    static constexpr uint32_t kType = 192;

    float m_Metres;
    uint8_t m_bEndsByHand;
};

/** @brief How fast it comes after the player. Class name from RTTI; 0x140562F00 (read). */
struct CameraTargetLerpRate : CameraLayer
{
    static constexpr uint32_t kType = 193;

    float m_Rate;
    uint8_t m_bEndsByHand;
};

/** @brief The same for the height alone. Class name from RTTI; 0x140562C00 (read). */
struct CameraTargetYLerpRate : CameraLayer
{
    static constexpr uint32_t kType = 194;

    float m_Rate;
    uint8_t m_bEndsByHand;
};

/** @brief It looks past the player. Class name from RTTI; 0x140563480 (read). */
struct CameraTargetPosOffset : CameraLayer
{
    static constexpr uint32_t kType = 195;

    float m_Offset[3];
    uint8_t m_bAdds;
    uint8_t m_bEndsByHand;
};

/** @brief It looks down by an angle. Class name from RTTI; 0x1405632B0 (read). */
struct CameraAnglePitch : CameraLayer
{
    static constexpr uint32_t kType = 200;

    float m_Pitch;      // radians
    uint8_t m_bInWorld; // else from where the body looks
};

/** @brief Shakes the camera by the name of a row. 0x14067A950 (read). */
struct ShakeCamera
{
    static constexpr uint32_t kType = 188;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Name;
};

/** @brief PadVibration. 0x14067DC80 (read). */
struct ShakePad
{
    static constexpr uint32_t kType = 157;

    enum class When : uint8_t
    {
        HasMet_maybe = 0,      // 0x140688DD0
        HasMetOther_maybe = 1, // 0x1406942A0
        Always = 2,
    };

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Name;
    When m_When; // +0x08
};

static_assert(offsetof(CameraLayer, m_Back) == 28 && sizeof(CameraLayer) == 48);

/** @brief Raises one of many flags. 0x14067C380 and 0x14069AAB0 (read). */
struct RaiseFlag
{
    static constexpr uint32_t kType = 164;

    /** @brief The numbers below 41 only wait to be asked for. Named are those that somebody asks for here. */
    enum Flag : uint8_t
    {
        // For the parts of a chain (StateActionSequential). m_Value is the number of the part that comes next.
        Flag_ToExec = 2,
        Flag_ToEnd = 3,
        Flag_Over = 4,          // the state is
        Flag_MetExec = 5,       // the next part when a blow has met,
        Flag_MetTargetExec = 6, // or the one whom the player aims at,
        Flag_RisesExec = 7,     // when it goes up in a jump,
        Flag_FallsExec = 8,     // when it goes up by less than m_Number, or down,
        Flag_LandedExec = 9,    // when it stands on the ground,
        Flag_PressedExec = 10,  // when the button that the state came from is pressed, is held, or is let go
        Flag_HeldExec = 11,
        Flag_ReleasedExec = 12,
        Flag_StickOutExec = 14, // the next part when the stick is out by m_Number or more, or
        Flag_StickInExec = 15,  // when it is no further out
        Flag_GuardedExec_maybe = 16, // an event of the state that nobody sends here
        Flag_MetEnd = 17,       // from here to 28 the same with the last part
        Flag_StickOutEnd = 26,
        Flag_StickInEnd = 27,
        Flag_MoveMayBegin = 34, // braking and landing may be cut short by walking
        Flag_MoveMayGoOn = 35,  // the same of landing while running
        Flag_PlacesLink = 31,   // the next blow of a combo may be on the ground after one in the air, and the other way round
        Flag_AttacksLink = 32,  // it may be the usual one after another situation; with an m_Value also in another place
        Flag_TurnRound = 36,    // the body turns to where the stick was thrown, in m_Number frames
        Flag_MayCatchItself = 37, // somebody who is thrown through the air may, when a button is pressed, or with an m_Value of 1 does
        Flag_NoLongerCatchesItself = 38,
        Flag_MayRollOver = 39, // the same of somebody who lies on the ground
        Flag_NoLongerRollsOver = 40,
        kPlainFlags = 41,
        Flag_StopRise = 44,
        Flag_MayJump = 45,
        Flag_MayNotJump = 46, // until the action is over
        Flag_NoDash = 49,
        Flag_KeepsWishes = 50,   // a button that is pressed counts until it is used
        Flag_ForgetsWishes = 51, // no longer; below 0 also what was pressed
        Flag_OutOfJump = 52,     // AttackKey::Situation::Jump
        Flag_NotOutOfJump = 53,
        Flag_GuardUp = 54,
        Flag_GuardDown = 55,
        Flag_GuardGoesOn = 56,
        Flag_GuardBeginsAnew = 57,
        Flag_GuardsInTime = 58, // from now on a blow is guarded at the right moment
        Flag_GuardsTooLate = 59,
        Flag_ActsAsUsual = 60,    // from here on no longer a blow, for magic, nor AttackKey::Situation::JustGuard. +0x3C0 of the controller
        Flag_StopsTime = 61,      // of a guard just in time: for a moment,
        Flag_PushesAttacker = 62, // and whoever has struck goes back
        Flag_MustGoOn = 71, // a talk does not cut the action short, until
        Flag_MayStop = 72,
        Flag_Draws = 73,    // the action draws the weapon, also when it is cut short
        Flag_PutsAway = 74, // the same for putting it away
        Flag_WeaponInHand = 75,
        Flag_WeaponAway = 76,
        Flag_MoveWeapon = 77, // from where it is, within m_Number seconds
        Flag_MayLean = 79,
        Flag_MayNotLean = 80, // with an m_Value the body is upright at once
        Flag_Upright = 81,
        Flag_OutOfDodge = 87, // AttackKey::Situation::Dodge, with the side in m_Value
        Flag_NotOutOfDodge = 88,
        Flag_TakesItem = 101,    // of "stripping": the hand is there. 0x1405846B0
        Flag_KeepsTarget = 104,  // whoever is aimed at now stays the one until
        Flag_ForgetsTarget = 105,
        Flag_GestureMayStop = 121, // of "talk_play", for who has nothing more to say
        Flag_GestureGoesOn = 122,
        Flag_DashMayBegin = 127, // a foot is where a run can go over into a dash
        Flag_NoLadderJump = 131, // over the upper end of a ladder it is too late for a jump
        Flag_Magic135 = 135, // these five go to the magic that waits for them, 0x14053C590
        Flag_MagicShoots = 136,
        Flag_Magic137 = 137,
        Flag_ChargeMayTurn = 138, // the pose with a charged magic: from here on its feet step round with the body
        Flag_LanceFlies = 139,
        Flag_Magic140 = 140,
    };

    uint32_t m_Type;
    uint8_t m_Flag;
    int32_t m_Value;
    float m_Number;
    tp::fnd::RelPtr<char> m_Button; // for the three of buttons: another one than the state's own
    int32_t m_PartCount;            // of further conditions for the stick, or for how long
};

} // namespace command

/** @brief Lists that wait for a message, by the hash of its name. */
using MessageMap = std::unordered_map<uint32_t, const command::ReserveCallCommandList*>;

/**
 * @brief Carries out the actions of a character. Class name from RTTI (vtable 0x140C883C8). Retail's keeps what the commands leave behind
 * as objects, which take it back when the action or the state is over; here ActorActionModel does.
 */
class ActionCommandExecutor final : public tp::fwk::ActionCommandExecutorBase
{
public:
    explicit ActionCommandExecutor(ActorActionBody& Actor) noexcept;

    /** @brief 0x140697FB0 (read): what the action before has left behind goes first. */
    bool Play(const char* Name) override;

    ActorActionBody& GetActor(void) const noexcept { return m_Actor; }

private:
    ActorActionBody& m_Actor; // +0xAE8, a handle
};

} // namespace snow
