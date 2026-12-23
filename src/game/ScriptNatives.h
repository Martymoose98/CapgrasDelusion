#pragma once

#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>

#include "game/CActorModelBase.h"
#include "libtp/math/KMath.h"
#include "tagscript/Machine.h"

/**
 * @brief The game's functions that the programs of animals and bosses call. The programs know only their numbers, so all names here are
 * ours; what each does is read at the address with it. Numbers are floats, and a text is its place in the program's file.
 */
namespace script_natives
{

inline constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;
inline constexpr float kDegreesPerRadian = 180.0f / std::numbers::pi_v<float>;

/** @brief Those of 0x1401277A0 that have to do with the program itself. */
enum class ProgramNative : int32_t
{
    ChangeMovementNow = -102,  // 0x1401287C1
    SetPreReceiveDamage = -36, // 0x140127AD0
    GetKind = -33,             // 0x1401278CE
    SetHitAttack = -30,        // 0x1401279C7
    ChangeState = -28,         // 0x1401285A9
    SetKind = -26,             // 0x1401278BC
    SetHitGround = -24,        // 0x140127B6F
    SetEnd = -21,              // 0x140127C43
    SetMessage = -19,          // 0x140127A66
    SetReceiveDamage = -17,    // 0x140127B05
    SetHitWall = -16,          // 0x140127B3A
    SetHitObject = -15,        // 0x140127BA4
    SetHitObjectInRange = -14, // 0x140127C0E
    SetDraw = -5,              // 0x1401286CD
    GetMovementValue = -4,     // 0x140128702
    SetMovementValue = -3,     // 0x14012874E
    ChangeMovement = -2,       // 0x140128C91
    Print = 0,                 // 0x14012EDE4: nothing in the released game
    IsRunning = 14,            // 0x140129129
    HasRunBefore = 15,         // 0x140129182
    RemoveSelf = 17,           // 0x1401291C3
    GetLifeSeconds = 18,       // 0x1401291F3
    GetMovementSeconds = 19,   // 0x140129209
    GetStateSeconds = 20,      // 0x14012923A
    GetStepSeconds = 22,       // 0x14012926C
    Wait = 23,                 // 0x140129282
    GetRandom = 24,            // 0x140129293
    GetSquareRoot = 32,        // 0x1401293A6
    IsModel = 466,             // 0x140123534
};

/** @brief Places and directions. */
enum class PlaceNative : int32_t
{
    ToOwnAxes = 74,        // 0x14012C2D7
    FromOwnAxes = 76,      // 0x14012C415
    TurnFromOwnAxes = 77,  // 0x14012C485
    GetPosition = 78,      // 0x14012C532
    GetLastWay = 79,       // 0x14012C57B
    GetAngle = 80,         // 0x14012C5E8
    SetPlace = 81,         // 0x14012C645
    MovePlace = 83,        // 0x14012C7A5
    AddToPosition = 84,    // 0x14012C846
    GetAngleTo = 97,       // 0x14012D206
    Turn = 101,            // 0x14012D716
    GetSurfaceAngle = 103, // 0x14012D818
    GetPartPlace = 321,    // 0x14011F331
    IsInArea = 363,        // 0x140121298
    IsTargetInArea = 364,  // 0x1401212EA
    GetAreaCenter = 366,   // 0x1401213D2
};

/** @brief The level. */
enum class CollisionNative : int32_t
{
    HasFloorAhead = 112,         // 0x14012E3C5
    SetFloorAheadDistance = 114, // 0x14012E3EE
    SetFloorAheadHeight = 116,   // 0x14012E40B
    SetFloorAheadAngle = 117,    // 0x14012E41A
    IsAtFloor = 118,             // 0x14012E432
    GetFloorNormal = 119,        // 0x14012E49D
    CheckLine = 121,             // 0x14012E5C3
    CheckSphere = 122,           // 0x14012E759
    HasHit = 124,                // 0x14012E829
    GetHitPoint = 125,           // 0x14012E835
    GetHitNormal = 126,          // 0x14012E84B
    SetHit = 130,                // 0x14012E8E8
};

/** @brief The model and its motions. */
enum class MotionNative : int32_t
{
    SetScale = 134,        // 0x14012EA48
    SetSpeed = 142,        // 0x14012EB77
    GetMotion = 144,       // 0x14012EB9A
    GetFrame = 145,        // 0x14012EBDD
    GetFrameCount = 147,   // 0x14012EC01
    PlayMotion = 148,      // 0x14012EC1A
    SetChannelWeight = 149, // 0x14012ED03
    GetChannelWeight = 150, // 0x14012ED1C
    ShowParts = 253,       // 0x14011C55B
    FindBone = 326,        // 0x14011F6B8
};

/** @brief The actor. */
enum class ActorNative : int32_t
{
    SetLife = 154,          // 0x14011A51E
    GetLife = 156,          // 0x14011A576
    SetBodyOffset = 161,    // 0x14011A676
    SetRadius = 163,        // 0x14011A6B8
    GetRadius = 164,        // 0x14011A6E1
    SetOtherRadius = 167,   // 0x14011A709
    SetHitRadius = 169,     // 0x14011A73A
    SetHeights_maybe = 171, // 0x14011A759
    SetHeight_maybe = 173,  // 0x14011A782
    SetWeight = 175,        // 0x14011A79B
    GetWeight = 176,        // 0x14011A7AC
    SetUnknown177 = 177,    // 0x14011A7BA, +0x14BC
    SetLooksOut = 179,      // 0x14011A7D9
    SetKeepsOthersOut = 181, // 0x14011A822
    SetSolid = 183,         // 0x14011A870
    SetFlag_maybe = 199,    // 0x14011AAAC, +0x1552B, for slot 64
    SetUnhittable = 203,    // 0x14011AB17
    GetAttack = 204,        // 0x14011AB28
    GetSheetValue = 205,    // 0x14011AB8A
    GetTimer = 247,         // 0x14011C4C1
    SetTimer = 248,         // 0x14011C4FD
    SetStance = 249,        // 0x14011C521
    SetSurfaceOffset = 251, // 0x14011C542
    SendToScript = 315,     // 0x14011F288
    GetGroup = 319,         // 0x14011F2EC
    TellGroup = 346,        // 0x140120DA7
    GetSightDistance = 388, // 0x140121A1A
    GetSightAngle = 389,    // 0x140121A3B
    EndScriptAction = 390,  // 0x140121A5C
    LeaveItem = 398,        // 0x140121CD3
    GetEagerness = 423,     // 0x140122507
    GetSheetTime = 424,     // 0x14012252E
    AddActionTarget = 427,  // 0x140122672
    RemoveActionTarget = 428, // 0x140122726
    SetHasBalls = 429,      // 0x140122743
    IsTurn = 438,           // 0x140122A95
    SetStepSounds = 439,    // 0x140122AD6
    SetOtherSounds = 440,   // 0x140122B1D
    SetTumbles_maybe = 441, // 0x140122B7E, +0x15524, for slot 110
    SetSteepestPitch = 449, // 0x140122CA5
    SetUnknown474 = 474,    // 0x1401238B6, +0x15560, for slot 101
    LeaveWord = 478,        // 0x14012397E
};

/** @brief Whom it is after. */
enum class TargetNative : int32_t
{
    GetPlayerNoise = 49,  // 0x14012C110
    GetPlace = 88,        // 0x14012CB73
    GetAngle = 89,        // 0x14012CBDC
    GetDistance = 92,     // 0x14012CF00
    IsFaster = 94,        // 0x14012D062
    GetDirection = 95,    // 0x14012D0C6
    GetFlatDirection = 96, // 0x14012D176
    Choose = 341,         // 0x1401206E1
    ChooseNearest = 343,  // 0x140120BAC
    GetWho = 344,         // 0x140120C89
};

/** @brief Hits and what is seen and heard of them. */
enum class HitNative : int32_t
{
    BeginBlow = 43,         // 0x14012AD97
    MakeHit = 46,           // 0x14012B3AF
    GetHitAngle = 131,      // 0x14012E984
    MakeEffect = 290,       // 0x14011DEDD
    StainGround = 293,      // 0x14011E229
    GetBloodSize = 294,     // 0x14011E709
    GetBloodHeight = 295,   // 0x14011E764
    PlaySound = 296,        // 0x14011E7B5
};

/** @brief The neck. */
enum class NeckNative : int32_t
{
    SetNeck = 380,       // 0x1401217CF
    ResetNeck = 381,     // 0x1401217F2
    SetNeckLimits = 382, // 0x140121807
    SetNeckReach = 383,  // 0x140121845
    CanLookAt = 384,     // 0x140121889
    LookAt = 385,        // 0x14012192D
    SetNeckSteps = 386,  // 0x1401219BC
};

/** @brief A value that the program did not give counts as 0. */
inline float GetFloat(std::span<const tagscript::Value> Arguments, size_t Index) noexcept
{
    return Index < Arguments.size() ? Arguments[Index].GetFloat() : 0.0f;
}

inline int32_t GetInt(std::span<const tagscript::Value> Arguments, size_t Index) noexcept
{
    return static_cast<int32_t>(GetFloat(Arguments, Index));
}

inline tp::K_MATH::CVector GetVector(std::span<const tagscript::Value> Arguments, size_t Index) noexcept
{
    return { GetFloat(Arguments, Index), GetFloat(Arguments, Index + 1), GetFloat(Arguments, Index + 2) };
}

/** @brief One of the three numbers of a vector; 0 for another axis. 0x14010A990 (read). */
inline float GetAxis(const tp::K_MATH::CVector& Vector, int32_t Axis) noexcept
{
    return Axis == 0 ? Vector.m_X : Axis == 1 ? Vector.m_Y : Axis == 2 ? Vector.m_Z : 0.0f;
}

inline tagscript::Value ToValue(bool Is) noexcept { return tagscript::Value(Is ? 1.0f : 0.0f); }

/** @brief A numbered place on a model, or by a number below 0 the actor itself, its middle, or a place over it. 0x140154630 (read). */
inline tp::K_MATH::CMatrix GetPlaceOf(const CActorModelBase& Who, int32_t Part) noexcept
{
    static constexpr int32_t kActor = -1;
    static constexpr int32_t kWaist = -2;
    static constexpr int32_t kOver = -3;
    static constexpr tp::K_MATH::CVector kAbove = { 0.0f, 2.0f, 0.0f }; // 0x140AEA000

    if (Part == kWaist)
    {
        return Who.GetWaistMatrix();
    }

    tp::K_MATH::CMatrix Place = Part == kActor || Part == kOver ? Who.GetMatrix() : Who.GetPartPlace(Part);

    if (Part == kOver)
    {
        Place.SetColumn(tp::K_MATH::kTranslationColumn, Who.GetPosition() + kAbove);
    }

    return Place;
}

} // namespace script_natives
