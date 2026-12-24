#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <memory>

#include "game/CAudioMan.h"
#include "game/CHandleMan.h"
#include "game/CollisionWorld.h"
#include "game/SoundGameObject.h"
#include "libtp/math/KMath.h"

class CActor;
struct DamageInfo;
struct DamageResult;

/** @brief What one actor, or a script, tells another one. The name is ours; retail passes the parts one by one. */
struct ActorMessage
{
    static constexpr int32_t kKilled = 3;  // a hit of its own was the last for m_pFrom: 0x1400FC610 (read)
    static constexpr int32_t kGuardedInTime = 1001; // its blow has met a guard at the right moment: 0x1406B2620 (read)
    static constexpr int32_t kUsed = 0x11; // the player has pressed the button there: 0x14035CA50 (read)

    // In a talk, to both of the two who have to do with a sentence: 0x1404E1B60 (read). m_pFrom is the other one. With m_Value 1 they only
    // look at them: who listens, and the player while the book speaks.
    static constexpr int32_t kTalkBegins = 0x25; // to all whom it names: 0x1404E2EF0
    static constexpr int32_t kTalkEnds = 0x26;   // to the same: 0x1404E2E70
    static constexpr int32_t kTalksWith = 0x27;
    static constexpr int32_t kTalkIsOver = 0x28;
    static constexpr int32_t kVoiceEnds = 0x4C; // to the one who speaks, also when the sentence has no voice: 0x1404E2AB0 (read)

    // From somebody whom the player speaks to: 0x1402FE4F0 and 0x1402FE230 (read). m_Value is 0 for a talk with the player's hands in it;
    // the answer is 1 if the player cannot.
    static constexpr int32_t kPersonTalks = 0x23;
    static constexpr int32_t kPersonIsDone = 0x24;

    // Of what somebody leaves, to the player: 0x1406C4E60 (read). They answer whether they can.
    static constexpr int32_t kTakesItem = 26;    // m_Value of the items, m_Count of them
    static constexpr int32_t kStripsAnimal = 27; // m_pFrom is the body

    static constexpr int32_t kHoldsBox = 1100; // ours, from a block to the player: retail's player asks the block itself, in 0x1406B3280
    static constexpr int32_t kOpensDoor = 0x29; // from a door to the player, whose hand is asked for; 0 if they cannot: 0x14010D649 (read)

    // From a mark to the one who bears it, as retail's handler for enemies knows them: 0x140199A50 (read). m_Value: how strong the hit was.
    static constexpr int32_t kMarkIsHit = 1007;
    static constexpr int32_t kMarkIsBroken = 1009; // the last one
    static constexpr int32_t kMarkIsOver = 1010;   // its time

    // To everybody in the map: 0x14039BB10 (read).
    static constexpr int32_t kSceneBegins = 1002;
    static constexpr int32_t kSceneIsOver = 1003;
    static constexpr int32_t kPlayerFell = 1020; // and is back where a script wants them: 0x1403B11D0 (read). Who listens was not read

    int32_t m_Number = 0;
    CActor* m_pFrom = nullptr;
    int32_t m_Value = 0;
    int32_t m_Count = 0;
};

/**
 * @brief Whoever or whatever acts in a map: people, enemies, things, the level's old model. Class name from RTTI (vtable 0x140ADB180 with
 * 234 functions; 141 classes come from it). Built so far: its place, its way through a frame and the floor under it. The functions' names
 * are ours; the number behind each is its place in the vtable.
 */
class CActor
{
public:
    static constexpr uint32_t kMaxActors = 4096;
    static constexpr size_t kHitKinds = 4; // 1 to 3, and none
    using Handle = CHandle<CActor>;
    using HandleMan = CHandleMan<CActor, kMaxActors>;

    /** @brief What an actor is to the others, one bit each: they ask for some and leave others out. Only what was read has a name. */
    enum Kind : uint32_t
    {
        Kind_Unknown001 = 0x001, // the player strikes it
        Kind_Player = 0x002,    // 0x1406C40A0
        Kind_Companion = 0x004, // 0x14016F630
        Kind_Enemy = 0x008,     // 0x1405B4D20 and many more
        Kind_Unknown10 = 0x010, // enemies strike it, the player does not
        Kind_Person = 0x020,    // of a map: 0x14019DF50. No fall is deep to them: 0x1400DC360
        Kind_Level = 0x080,     // 0x1400F0BB0
        Kind_Event = 0x100,     // things that scripts place: 0x140165010. They take no turn among those who move
        Kind_Default = 0x200,   // 0x1401189D0
        Kind_Unknown800 = 0x800, // everybody strikes it
    };

    /** @brief 0x1401189D0 and 0x1400EDAA0 (read). */
    CActor(void);
    virtual ~CActor(void);

    CActor(const CActor&) = delete;
    CActor& operator=(const CActor&) = delete;

    /** @brief 0x1400B1550 (read). */
    static HandleMan& GetHandles(void);

    /** @brief The actor behind a handle, or null when it is gone. 0x1400B1960 (read). */
    static CActor* Find(const Handle& Which) noexcept { return GetHandles().Find(Which); }

    // One frame, in this order. Seconds are the actor's own: the game's times GetSpeed().

    /** @brief 150: 0x14003CC50 does nothing. The motion goes on here. */
    virtual void PrepareExecute(float /*Seconds*/) {}

    /**
     * @brief 154, then 155 to 157. The first of those three that answers false ends it, and the manager removes the actor. 0x1400E0260
     * (read).
     */
    bool Execute(float Seconds);

    /** @brief 158: 0x1400E3B90 (read). A model gets its matrices here. */
    virtual void UpdateModel(float /*Seconds*/) {}

    /**
     * @brief 9: takes the way of this frame against walls and floors, and says whether there was one. 0x1400DC360 (read). Seconds are the
     * game's. The player has a way of its own (snow::ActorActionBody). Not built: what is different for somebody whom another actor carries
     * (0x1400DB8A0).
     */
    virtual bool CollideWithLevel(float Seconds, uint32_t Frame);

    /** @brief 204: goes the way of this frame. 0x1400E48F0 (read). */
    virtual void ApplyWay(void) noexcept;

    /** @brief 159: 0x1400E2590 (read). */
    virtual void LastUpdate(float /*Seconds*/) {}

    /** @brief 160: hands over what is to be drawn. */
    virtual void Draw(void) {}

    /** @brief 180: hears something. What the answer means depends on the message; 0 if it does not care. */
    virtual int32_t HandleMessage(const ActorMessage& /*Message*/) { return 0; }

    /** @brief 181: what a script tells it: a number, and a value that belongs to it. 0x1400E23B0 (read) knows two of them. */
    virtual int32_t HandleScriptMessage(int32_t Number, int32_t Value);

    // Its place.

    const tp::K_MATH::CMatrix& GetMatrix(void) const noexcept { return m_Matrix; }
    tp::K_MATH::CVector GetPosition(void) const noexcept { return m_Matrix.GetColumn(tp::K_MATH::kTranslationColumn); }

    /** @brief 199: 0x1400EA4A0 (read). */
    virtual void SetMatrix(const tp::K_MATH::CMatrix& Matrix) noexcept;

    /** @brief 188: 0x1400EA380 (read). */
    virtual void SetPosition(const tp::K_MATH::CVector& Position) noexcept;

    /** @brief 200: puts it somewhere else at once, on the floor below if it is to stand there. 0x1400E4A90 (read). */
    virtual void PlaceAt(const tp::K_MATH::CMatrix& Matrix, bool OnFloor);

    /**
     * @brief 19: stands on the floor between Above over it and Depth under it. With Always and no floor it goes back to the last one.
     * 0x1400DBCE0 (read).
     */
    virtual bool PutOnFloor(float Depth, bool Always, float Above);

    /** @brief 75: over the floor, or on the way up. 0x1400E9F20 (read). */
    virtual bool IsInAir(void) const noexcept { return m_FloorDistance > 0.0f || m_RiseSpeed > 0.0f; }

    /** @brief 13 and 14: the groups that are walls to it, and those that are floors and ceilings. 0x1400E06E0 and 0x1400E0DD0 (read). */
    virtual uint32_t GetWallGroups(void) const noexcept;
    virtual uint32_t GetCeilingGroups(void) const noexcept;

    // What it is to the level. CActor's own answers, all read; classes have others.

    /** @brief 191: the middle of the sphere that keeps it off walls. 0x1400BEB70. */
    virtual tp::K_MATH::CVector GetWaist(void) const noexcept;

    /** @brief Its place, moved to that middle: where most of its effects are. 0x1400E0560 (read). */
    tp::K_MATH::CMatrix GetWaistMatrix(void) const noexcept;

    /** @brief And from its feet to there, along its own axes. +0x1C0. */
    const tp::K_MATH::CVector& GetWaistOffset(void) const noexcept { return m_WaistOffset; }

    /** @brief Whether it lies there and can do nothing: 0x1402AE400 (read), which asks the player (0x1406BF930) or a companion (340). */
    virtual bool IsHelpless(void) const noexcept { return false; }

    /** @brief Whether a blow or a spell of its own is on: 0x1406BF720 (read) for the player, 337 for the others. */
    virtual bool IsStriking(void) const noexcept { return false; }

    /** @brief 192: a place over its feet. 0x1400EA450. */
    virtual tp::K_MATH::CVector GetShin(void) const noexcept;

    /** @brief 101: where the marker hangs that says that the player can do something with it. 0x1400EA0C0 (read). */
    virtual tp::K_MATH::CVector GetMarkerPlace(void) const noexcept;

    /** @brief 203: where others look: 0x1400E0C50 for one without a head. */
    virtual tp::K_MATH::CVector GetLookPlace(void) const noexcept;

    /**
     * @brief 202: from where it sees, with its axes: left, up, ahead; others who look for it look there, too. 0x1400E0C50 (read), the same
     * place. People of a map have one of their own.
     */
    virtual tp::K_MATH::CMatrix GetSightPlace(void) const noexcept;

    /** @brief What a gauge shows of its life, 0 to 1. Slot 299 of those that can be fought; the others never lose any here. */
    virtual float GetLifeShare(void) const noexcept { return 1.0f; }

    /** @brief 207: how large that sphere is. 0x1400F06F0. */
    virtual float GetRadius(void) const noexcept { return m_Radius; }

    // What it is to the others: the same sphere, with a weight.

    /** @brief 43: whether others have to go round it. Nobody has to for CActor's own (0x14005E910); classes of people and enemies say yes. */
    virtual bool IsSolid(void) const noexcept { return false; }

    /** @brief 40: whether it is there for the others at all; nothing to CActor's own. 0x14003CC50. */
    virtual void SetInWay(bool /*Value*/) noexcept {}

    /** @brief 47: whether it keeps those outside that run into it and are lighter. 0x14003EA60. */
    virtual bool KeepsOthersOut(void) const noexcept { return true; }

    /** @brief 46: the lighter one gives way. 0x1400F0BA0; in kilograms, it seems: 70 for the player, 55 to 500 for others. */
    virtual float GetWeight(void) const noexcept { return m_Weight; }

    /** @brief 167: somebody has run into it, or it into somebody, and one of them stops. 0x14003CC50. */
    virtual void OnTouch(CActor& /*Other*/) {}

    /** @brief 168: somebody is in its way, and it tries to go on beside them. 0x14003CC50. */
    virtual void OnBlocked(CActor& /*Other*/) {}

    /** @brief 169: somebody is within GetNearDistance, in every frame. */
    virtual void OnNear(CActor& /*Other*/) {}

    /** @brief How far around itself it notices others. +0x14BC; 0 for who does not care. */
    float GetNearDistance(void) const noexcept { return m_NearDistance; }
    void SetNearDistance(float Value) noexcept { m_NearDistance = Value; }

    /** @brief 210: whether another sphere is in its own. 0x1400EA570 (read). */
    bool IsTouching(const tp::K_MATH::CVector& Center, float Radius) const noexcept;

    /**
     * @brief 211: puts the middle of another sphere outside of its own, on request only over the ground. False if it is not in it.
     * 0x1400E15E0 (read).
     */
    bool PushOut(tp::K_MATH::CVector& Center, float Radius, bool OverGround) const noexcept;

    /** @brief 12 and 10: whether the level is there for it at all, and whether walls are not. */
    virtual bool CollidesWithLevel(void) const noexcept { return true; }
    virtual bool PassesWalls(void) const noexcept { return false; }

    /** @brief 8: whether it looks all round for walls: every eighth frame, or while it is at one. 0x1400E1340. */
    virtual bool LooksForWalls(uint32_t Frame) const noexcept;

    /** @brief 16 and 17: told about its floor in every frame; kept on a floor that goes down. */
    virtual bool LandsAlways(void) const noexcept { return false; }
    virtual bool KeepsToFloor(void) const noexcept { return false; }

    /** @brief 68: what has no life has always one, and falls and water are the end of it. */
    virtual bool IsAlive(void) const noexcept { return true; }

    /** @brief 59: from how many metres on a fall is the end. 0x1400E9EC0. */
    virtual float GetDeadlyFall(void) const noexcept;

    /** @brief 105 to 107: whether it flies; whether it goes up a wall; whether a way down is a fall. 0x1400EA270. */
    virtual bool IsFlying_maybe(void) const noexcept { return false; }
    virtual bool IsClimbing_maybe(void) const noexcept { return false; }
    virtual bool IsFalling_maybe(void) const noexcept { return !IsClimbing_maybe(); }

    /** @brief How it goes on in this frame. +0x190, valid while +0x1D0 is set. */
    void SetWay(const tp::K_MATH::CVector& Way) noexcept;
    void AddWay(const tp::K_MATH::CVector& Way) noexcept { SetWay(m_Way + Way); }
    bool HasWay(void) const noexcept { return m_bHasWay; }

    /** @brief It stays where it is. In 0x14014E240 (read). */
    void DropWay(void) noexcept
    {
        m_Way = {};
        m_bHasWay = false;
    }
    const tp::K_MATH::CVector& GetWay(void) const noexcept { return m_Way; }

    /** @brief The way of the frame before. +0x1A0. */
    const tp::K_MATH::CVector& GetLastWay(void) const noexcept { return m_LastWay; }

    /** @brief How fast it went in the frame before, metres a second. In 0x1400E04A0 (read), with the places of the last frames. */
    tp::K_MATH::CVector GetVelocity(void) const noexcept { return m_LastWay * (m_FrameSeconds > 0.0f ? 1.0f / m_FrameSeconds : 0.0f); }

    /** @brief A way for the next frame: somebody pushes. +0x1B0. */
    void SetNextWay(const tp::K_MATH::CVector& Way) noexcept { m_NextWay = Way; }

    const CollisionHit& GetFloor(void) const noexcept { return m_Floor; }

    // What it is.

    const Handle& GetHandle(void) const noexcept { return m_Handle; }
    cgl::collision::Owner GetOwner(void) const noexcept { return { m_Handle.m_Index, m_Handle.m_Serial }; }

    /** @brief 48: 0x1400E9EA0 and 0x1400E33C0 (read). */
    virtual uint32_t GetKind(void) const noexcept { return m_Kind; }
    void SetKind(uint32_t Value) noexcept { m_Kind = Value; }

    /** @brief The number it was made with. +0x1DC. */
    int32_t GetClassNumber(void) const noexcept { return m_ClassNumber; }
    void SetClassNumber(int32_t Value) noexcept { m_ClassNumber = Value; }

    /** @brief Actors are numbered as they are made. +0x1E0. */
    void SetNumber(uint32_t Value) noexcept { m_Number = Value; }
    uint32_t GetNumber(void) const noexcept { return m_Number; }

    /** @brief +0x13E4. */
    void SetActive(bool Value) noexcept { m_bIsActive = Value; }
    bool IsActive(void) const noexcept { return m_bIsActive; }

    /** @brief +0x13E5. */
    void SetShown(bool Value) noexcept { m_bIsShown = Value; }
    bool IsShown(void) const noexcept { return m_bIsShown; }

    /**
     * @brief A scene moves it: its motions go on with the scene, it goes nowhere by itself and decides nothing. In retail an actor of a
     * scene stands still for every pause (0x1400E3880 with 1023, read), and a scene is one.
     */
    void SetMovedByScene(bool Value) noexcept { m_bIsMovedByScene = Value; }
    bool IsMovedByScene(void) const noexcept { return m_bIsMovedByScene; }

    /** @brief How fast its time goes. +0x13DC. */
    void SetSpeed(float Value) noexcept { m_Speed = Value; }
    float GetSpeed(void) const noexcept { return m_Speed; }

    /** @brief 222: whether its time goes on as it is while the game's stands still or slows down. 0x1400EA810 (read). */
    virtual bool HasOwnTime(void) const noexcept { return m_bHasOwnTime; }

    /**
     * @brief 6: nothing of what it was doing goes on, and it falls no more. 0x1400E3830 (read) for one that is only there; classes have
     * their own.
     */
    virtual void ResetStatus(void) noexcept;

    /** @brief The player never locks on to it, and no shot of theirs turns to it: +0x09 and +0x0A, for scripts. */
    void SetNeverLocked(bool Value) noexcept { m_bIsNeverLocked = Value; }
    void SetNeverHomedAt(bool Value) noexcept { m_bIsNeverHomedAt = Value; }
    bool IsNeverLocked(void) const noexcept { return m_bIsNeverLocked; }
    bool IsNeverHomedAt(void) const noexcept { return m_bIsNeverHomedAt; }

    // What it is to hits: DamageMan asks. CActor's own answers, all read; classes have others.

    /** @brief 70: whom its own hits can meet, by GetKind. 0x1400E9F10. */
    virtual uint32_t GetTargets(void) const noexcept { return Kind_Player | Kind_Companion | Kind_Unknown10; }

    /** @brief 78: for whom it strikes: hits spare that one, and a wall of theirs does not shield anybody. 0x140043790. */
    virtual const CActor* GetMaster(void) const noexcept { return this; }

    /** @brief 39: whether a hit can meet it. 0x1400E9E70. */
    virtual bool CanBeHit(void) const noexcept { return !IsDead(); }

    /** @brief 18: whether walls shield it. 0x14003EA60. */
    virtual bool IsShieldedByWalls(void) const noexcept { return true; }

    /** @brief 82 to 84: the balls that a hit has to touch. One round the waist: 0x1400E9FA0, 0x1400E9FC0 and 0x1400E9FD0. */
    virtual int32_t GetHitBallCount(void) const noexcept { return m_bHasHitBall && m_bIsShown ? 1 : 0; }
    virtual float GetHitBallRadius(int32_t /*Ball*/) const noexcept { return m_HitRadius; }
    virtual tp::K_MATH::CVector GetHitBallCenter(int32_t /*Ball*/) const noexcept { return GetWaist(); }

    /**
     * @brief 212 to 214, which work the touch out: who is a box to hits and no balls has half its edges here, round the waist and along its
     * own axes. Nothing for everybody else.
     */
    virtual std::optional<tp::K_MATH::CVector> GetHitBox(void) const noexcept { return std::nullopt; }

    /** @brief 85 and 87: the points at which the player can aim. 0x1400E9FF0 and 0x1400F0AC0 (read): for most the balls. */
    virtual int32_t GetAimPointCount(void) const noexcept { return GetHitBallCount(); }
    virtual tp::K_MATH::CVector GetAimPoint(int32_t Point) const noexcept { return GetHitBallCenter(Point); }

    /** @brief Where the ring on a target is to be seen; the second place that 87 gives. */
    virtual tp::K_MATH::CVector GetAimMarkPlace(int32_t Point) const noexcept { return GetAimPoint(Point); }

    static constexpr int32_t kNoBody = -1;

    /**
     * @brief 98: with this in the place of a ball a hit has met the collision of its model. Machines and giants have it, whom no ball fits
     * (measured in the vtables); 0x1400EA050 (read) says that there is none.
     */
    virtual int32_t GetBodyNumber(void) const noexcept { return kNoBody; }

    /** @brief 53: 0x140041470 (read) says no. Four of the bosses say yes, for whom scripts have rules of their own; none of them is built. */
    virtual bool IsBoss(void) const noexcept { return false; }

    /**
     * @brief 218: whether blows sound and spark on it as on metal. 0x140041470 (read) says no; who has armour and machines say yes, which
     * is not built (0x14019F6C0).
     */
    virtual bool IsHard(void) const noexcept { return false; }

    /** @brief 215: a last word before the hit counts. 0x14003EA60. */
    virtual bool AcceptsHit(const DamageInfo& /*Hit*/) const noexcept { return true; }

    /** @brief 186: not twice by one blow, and not so soon after another. 0x1400E1460 (read). */
    virtual bool IsNewHit(const DamageInfo& Hit) const noexcept;

    /** @brief 187: remembers the blow, then takes the hit. 0x1400E34B0 (read). @return whether it has done anything */
    bool MeetHit(DamageInfo& Hit, DamageResult& Result, int32_t Ball);

    /** @brief 173: what became of a hit of its own, also when nothing did. */
    virtual void OnOwnHit(CActor& /*Target*/, const DamageResult& /*Result*/, const DamageInfo& /*Hit*/) {}

    /** @brief For how long nothing hits it. +0x270. */
    void SetUnhittableTime(float Seconds) noexcept { m_UnhittableTime = Seconds; }
    float GetUnhittableTime(void) const noexcept { return m_UnhittableTime; }

    // What is heard of it.

    /** @brief A sound of its own, by the event's name: it goes where the actor goes. 0x1400DE9B0 (read). */
    SoundHandle PlaySe(const char* Name, float Volume = 1.0f, float Seconds = 0.0f);

    /** @brief 147, just before the next one: takes its effects along. */
    virtual void UpdateEffects(void) {}

    /** @brief 148: once a frame, when it is where it will be drawn. The part of 0x1400E4290 (read) that has to do with sound. */
    void UpdateSound(void);

    /** @brief For all sounds that come from it, the present objects and those to come. In 0x1406AC150 and its neighbours (read). */
    virtual void SetSoundSwitch(const char* Group, const char* Value);

    /** @brief 163, 183: about to be removed. */
    virtual void OnRemove(void) {}

    /** @brief 72 and 73: what whoever beats it gets, of experience and of magic. 0x140041470 (read). */
    virtual int32_t GetExperience(void) const noexcept { return 0; }
    virtual int32_t GetMagicOfDeath(void) const noexcept { return 0; }

    /** @brief While it is above 0 the actor is there for nobody any more. +0x1E8. */
    bool IsDead(void) const noexcept { return m_DeadFrames > 0; }

    /** @brief One frame less to be dead: whether that was the last one. 0x14014D590 (read). */
    bool AgeAfterDeath(void) noexcept { return --m_DeadFrames == 0; }
    void Die(void) noexcept;

protected:
    /** @brief 171: 0x14005E910 (read): nothing hurts what is only an actor. @return whether the hit has done anything */
    virtual bool TakeHit(DamageInfo& /*Hit*/, DamageResult& /*Result*/, int32_t /*Ball*/) { return false; }

    /** @brief 154: 0x1400DBF10 (read). */
    virtual void ExecuteFirst(float Seconds);

    /** @brief 155 to 157: what the actor decides. */
    virtual bool ExecuteSecond(float /*Seconds*/) { return true; }
    virtual bool ExecuteThird(float /*Seconds*/) { return true; }
    virtual bool ExecuteFourth(float /*Seconds*/) { return true; }

    /** @brief 165 and 166: has come to a floor, or to a wall. */
    virtual void OnLanding(const CollisionHit& /*Floor*/) {}
    virtual void OnWall(const CollisionHit& /*Wall*/) {}

    /** @brief 176: has fallen too deep. 177, which is told when it arrives below, only passes it on (0x1400E3870, read). */
    virtual void OnDeadlyFall(void) {}

    /** @brief 178: is in water, or where nobody comes back from. 0x1400E36B0 (read) without the splash. */
    virtual void OnDeadlyGround(const CollisionHit& Ground);

    /**
     * @brief A sphere next to what it has touched, moved only over the ground: a wall does not lift. False if there is no such place.
     * 0x1400E0DE0 (read).
     */
    static bool PushOverGround(tp::K_MATH::CVector& Center, const CollisionHit& Wall, float Distance) noexcept;

    /** @brief The matrices of the last two frames. A ring at +0xE0. */
    void RememberMatrix(void) noexcept;

    tp::K_MATH::CMatrix m_Matrix;                      // +0x90
    std::array<tp::K_MATH::CMatrix, 2> m_LastMatrices; // +0x110
    size_t m_NextMatrix = 0;                           // +0xF8
    tp::K_MATH::CVector m_Way;                         // +0x190
    tp::K_MATH::CVector m_LastWay;                     // +0x1A0
    tp::K_MATH::CVector m_NextWay;                     // +0x1B0
    float m_FrameSeconds = 0.0f;                       // how long this frame is
    bool m_bHasWay = false;                            // +0x1D0
    float m_NearDistance = 0.0f;                       // +0x14BC, metres
    float m_RiseSpeed = 0.0f;                          // +0x1F4
    float m_OtherRiseSpeed_maybe = 0.0f;               // +0x244, the higher of the two counts
    float m_UnhittableTime = 0.0f;                     // +0x270, after a hit
    tp::K_MATH::CVector m_FloorPoint;                  // +0x1420, the floor under it, also while it is in the air
    tp::K_MATH::CVector m_FloorNormal;                 // +0x1430
    float m_FloorDistance = 0.0f;                      // +0x1440
    float m_FallenWay = 0.0f;                          // +0x1444, metres down since the last floor
    tp::K_MATH::CVector m_WaistOffset;                 // +0x1C0
    float m_Radius = 0.0f;                             // +0x14B0
    float m_Weight = 0.0f;                             // +0x14C0
    CollisionHit m_Floor;                              // +0x1450, what it stands on
    float m_HitRadius = 0.0f;                          // +0x14B4
    bool m_bHasHitBall = true;                         // +0x13E7

    /** @brief Whom slots 165 and 166 have been told about in this frame: once each. */
    struct Touched
    {
        bool m_bFloor = false;
        bool m_bWall = false;
    };

private:
    void Touch(const CollisionHit& Hit, Touched& Told);
    float StopAtLevel(Touched& Told);
    float LeaveWalls(Touched& Told, float Length);
    void FindFloor(Touched& Told, float Seconds);
    void FindDeadlyGround(void);

    static constexpr int32_t kFramesAtWall = 3;

    bool m_bIsNeverLocked = false;  // +0x09
    bool m_bIsNeverHomedAt = false; // +0x0A
    int32_t m_WallFrames = 0;       // +0x1418
    std::array<uint32_t, kHitKinds> m_LastBlows = {}; // +0x274, by DamageInfo::m_Kind
    Handle m_Handle;                // +0xD0
    uint32_t m_Kind = Kind_Default; // +0x1D4
    int32_t m_ClassNumber = 0;      // +0x1DC
    uint32_t m_Number = 0;          // +0x1E0
    int32_t m_DeadFrames = 0;       // +0x1E8
    float m_Speed = 1.0f;           // +0x13DC
    bool m_bIsMovedByScene = false;
    bool m_bIsActive = true;        // +0x13E4
    bool m_bIsShown = true;         // +0x13E5
    bool m_bHasOwnTime = false;     // +0x140B

    // +0x13F0, an ActorSoundObject. Retail's is there from the start, ours from the first sound on.
    std::unique_ptr<tp::sound::GameObject> m_pSound;
    tp::sound::SwitchList m_SoundSwitches;
};
