#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "game/CAudioMan.h"
#include "game/CHandleMan.h"
#include "game/CollisionWorld.h"
#include "libtp/math/KMath.h"

/**
 * @brief Whoever or whatever acts in a map: people, enemies, things, the level's old model. Class name from RTTI (vtable 0x140ADB180 with
 * 234 functions; 141 classes come from it). Built so far: its place, its way through a frame and the floor under it. The functions' names
 * are ours; the number behind each is its place in the vtable.
 */
class CActor
{
public:
    static constexpr uint32_t kMaxActors = 4096;
    using Handle = CHandle<CActor>;
    using HandleMan = CHandleMan<CActor, kMaxActors>;

    /** @brief What an actor is to the others, one bit each: they ask for some and leave others out. Only what was read has a name. */
    enum Kind : uint32_t
    {
        Kind_Player = 0x002,  // 0x1406C40A0
        Kind_Level = 0x080,   // 0x1400F0BB0
        Kind_Default = 0x200, // 0x1401189D0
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

    /** @brief 9: takes the way of this frame against the level. Not built for actors in general: 0x1400DC360. */
    virtual void CollideWithLevel(void);

    /** @brief 204: goes the way of this frame. 0x1400E48F0 (read). */
    virtual void ApplyWay(void) noexcept;

    /** @brief 159: 0x1400E2590 (read). */
    virtual void LastUpdate(float /*Seconds*/) {}

    /** @brief 160: hands over what is to be drawn. */
    virtual void Draw(void) {}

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

    /** @brief How it goes on in this frame. +0x190, valid while +0x1D0 is set. */
    void SetWay(const tp::K_MATH::CVector& Way) noexcept;
    void AddWay(const tp::K_MATH::CVector& Way) noexcept { SetWay(m_Way + Way); }
    const tp::K_MATH::CVector& GetWay(void) const noexcept { return m_Way; }

    /** @brief The way of the frame before. +0x1A0. */
    const tp::K_MATH::CVector& GetLastWay(void) const noexcept { return m_LastWay; }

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

    /** @brief How fast its time goes. +0x13DC. */
    void SetSpeed(float Value) noexcept { m_Speed = Value; }
    float GetSpeed(void) const noexcept { return m_Speed; }

    /** @brief 222: whether its time goes on as it is while the game's stands still or slows down. 0x1400EA810 (read). */
    virtual bool HasOwnTime(void) const noexcept { return m_bHasOwnTime; }

    // What is heard of it.

    /** @brief A sound of its own, by the event's name: it goes where the actor goes. 0x1400DE9B0 (read). */
    SoundHandle PlaySe(const char* Name, float Volume = 1.0f, float Seconds = 0.0f);

    /** @brief 148: once a frame, when it is where it will be drawn. The part of 0x1400E4290 (read) that has to do with sound. */
    void UpdateSound(void);

    /** @brief 163, 183: about to be removed. */
    virtual void OnRemove(void) {}

    /** @brief While it is above 0 the actor is there for nobody any more. +0x1E8. */
    bool IsDead(void) const noexcept { return m_DeadFrames > 0; }

    /** @brief One frame less to be dead: whether that was the last one. 0x14014D590 (read). */
    bool AgeAfterDeath(void) noexcept { return --m_DeadFrames == 0; }
    void Die(void) noexcept;

protected:
    /** @brief 154: 0x1400DBF10 (read). */
    virtual void ExecuteFirst(float Seconds);

    /** @brief 155 to 157: what the actor decides. */
    virtual bool ExecuteSecond(float /*Seconds*/) { return true; }
    virtual bool ExecuteThird(float /*Seconds*/) { return true; }
    virtual bool ExecuteFourth(float /*Seconds*/) { return true; }

    /** @brief 165: has come down on a floor. */
    virtual void OnLanding(const CollisionHit& /*Floor*/) {}

    /** @brief The matrices of the last two frames. A ring at +0xE0. */
    void RememberMatrix(void) noexcept;

    tp::K_MATH::CMatrix m_Matrix;                      // +0x90
    std::array<tp::K_MATH::CMatrix, 2> m_LastMatrices; // +0x110
    size_t m_NextMatrix = 0;                           // +0xF8
    tp::K_MATH::CVector m_Way;                         // +0x190
    tp::K_MATH::CVector m_LastWay;                     // +0x1A0
    tp::K_MATH::CVector m_NextWay;                     // +0x1B0
    bool m_bHasWay = false;                            // +0x1D0
    float m_RiseSpeed = 0.0f;                          // +0x1F4
    float m_StopTime_maybe = 0.0f;                     // +0x270, only counted down
    tp::K_MATH::CVector m_FloorPoint;                  // +0x1420, the floor under it, also while it is in the air
    tp::K_MATH::CVector m_FloorNormal;                 // +0x1430
    float m_FloorDistance = 0.0f;                      // +0x1440
    CollisionHit m_Floor;                              // +0x1450, what it stands on

private:
    Handle m_Handle;                // +0xD0
    uint32_t m_Kind = Kind_Default; // +0x1D4
    int32_t m_ClassNumber = 0;      // +0x1DC
    uint32_t m_Number = 0;          // +0x1E0
    int32_t m_DeadFrames = 0;       // +0x1E8
    float m_Speed = 1.0f;           // +0x13DC
    bool m_bIsActive = true;        // +0x13E4
    bool m_bIsShown = true;         // +0x13E5
    bool m_bHasOwnTime = false;     // +0x140B

    // +0x13F0, an ActorSoundObject. Retail's is there from the start, ours from the first sound on.
    std::unique_ptr<tp::sound::GameObject> m_pSound;
};
