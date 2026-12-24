#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "game/CActor.h"
#include "game/TargetSpec.h"
#include "libtp/math/KMath.h"

namespace snow
{

/**
 * @brief Whom the player aims at, from frame to frame, and whom it has locked on to. The part at +0x64038 of the player; it has no type
 * information, so the names are ours.
 */
class TargetFinder
{
public:
    /** @brief Why somebody was remembered; the lower, the more it counts. */
    enum class Reason : uint8_t
    {
        Locked = 0,
        Attacker = 1, // has hit the player
        Guarded = 2,  // its blow was guarded at the right moment
        Mark = 3,     // one of ActionMarkers' next to the player (0x1406CC210); also for whom the stick points at
        ByAction = 4, // an action has said so
        LastHit = 5,  // was hit by the player
        Stick = 6,
        LastTarget = 7,
        None = 8,
    };

    /** @brief One of the points at which an actor can be aimed. */
    struct Target
    {
        CActor::Handle m_Actor;
        int32_t m_Ball = 0;
        tp::K_MATH::CVector m_Place;
        Reason m_Reason = Reason::None;
        bool m_bIsFar = false; // only reached because it was the target before
        bool m_bIsOffScreen = false;
        float m_Score = 0.0f;          // as the camera looks, without what the reason adds
        float m_ScoreOfBody = 0.0f;    // the same as the body looks
        float m_StickDistance = -1.0f; // below 0 when the stick points elsewhere
    };

    /** @brief What the finder has to know of the player. */
    struct View
    {
        const CActor* m_pPlayer = nullptr;
        tp::K_MATH::CVector m_Stick; // in the world
        tp::K_MATH::CMatrix m_Camera;
        bool m_bIsOwnCamera = true;
    };

    /** @brief For whom a script does away with a condition. The numbers are the scripts' own. */
    enum class Free : uint8_t
    {
        Nobody = 0,
        AllButBosses = 1,
        Bosses = 2,
        Everybody = 3,
    };

    /**
     * @brief How far away somebody may be, and whether they have to be in the picture. +0x30C2 and +0x30C3, until Clear. Their meaning is
     * read in 0x140544870 and 0x1405469D0, where they are asked for.
     */
    void SetFreeOfRange(Free Whom) noexcept { m_FreeOfRange = Whom; }
    void SetFreeOfPicture(Free Whom) noexcept { m_FreeOfPicture = Whom; }

    /** @brief The row has to stay; null for none. 0x1405469C0 (read). */
    void SetSpec(const TargetSpec* pSpec) noexcept { m_pSpec = pSpec; }

    /** @brief 0x1405469D0 (read), but for what scripts and some bosses change about it. */
    void Update(const View& From, float Seconds);

    /** @brief The best one that can be seen, or null. 0x140648050 (read). */
    const Target* GetBest(void) const noexcept;

    /** @brief Whether there is one at all, be it far away or out of the picture. */
    bool HasAny(void) const noexcept { return !m_Targets.empty(); }

    bool IsLocked(void) const noexcept { return !m_Targets.empty() && m_Targets.front().m_Reason == Reason::Locked; }

    /** @brief See TargetSpec::m_StickWinsAngle. */
    float GetStickWinsAngle(void) const noexcept { return m_pSpec != nullptr ? m_pSpec->m_StickWinsAngle : 0.0f; }

    /** @brief Locks on to the first one, also when it cannot be seen. False for none. 0x140546950 (read). */
    bool Lock(void) noexcept;

    /** @brief 0x140546820 (read). */
    void Lock(const CActor& Actor) noexcept;

    /** @brief 0x140545C90 (read). */
    void Unlock(void) noexcept
    {
        Forget(Reason::Locked);
        m_MarkOf = {};
    }

    /** @brief To the next one to a side; below 0 is to the left. For this frame only. +0x30B8. */
    void RequestNext(float Side) noexcept { m_NextSide = Side; }

    /** @brief 0x140546510, 0x140546560 and 0x1405466E0 (read). */
    void Remember(const CActor& Actor, Reason Why, int32_t Ball = kAnyBall) noexcept;

    void Forget(Reason Why) noexcept { Get(Why) = {}; }

    /** @brief 0x140545AA0 (read). */
    void Clear(void) noexcept;

    static constexpr int32_t kAnyBall = -1;

private:
    struct Memory
    {
        CActor::Handle m_Actor;
        int32_t m_Ball = kAnyBall;
        float m_Seconds = 0.0f;
    };

    static constexpr size_t kReasons = 9;

    struct Frames;

    static bool IsAmong(Free Whom, const CActor& Actor) noexcept;

    Memory& Get(Reason Why) noexcept { return m_Memories[static_cast<size_t>(Why)]; }
    /** @brief 0x1405445C0 (read). @param Radius below 0 for one that counts wherever it is */
    void Judge(const Frames& From, const CActor& Actor, float Radius, Reason Why, int32_t OnlyBall);

    /** @brief 0x140544870 (read). */
    void JudgeBall(const Frames& From, const CActor& Actor, float Radius, Reason Why, int32_t Ball);

    /** @brief Lets go of a locked one that is dead or too far away, or that bears marks: then those are the target. */
    void KeepLocked(const Frames& From);

    /** @brief After that another one is locked: the best for the body, but see FindInPlace. In 0x140545F80 (read). */
    void LockAgain(void) noexcept;

    /** @brief Of marks and their bearer the one that takes the other's place in a lock, or null. In 0x140545F80 (read). */
    const Target* FindInPlace(void) const noexcept;

    void LockNext(const Frames& From);

    const TargetSpec* m_pSpec = nullptr;
    std::array<Memory, kReasons> m_Memories; // +0x0C
    std::vector<Target> m_Targets;           // +0xA0, the best first
    CActor::Handle m_Before;                 // +0x2EE4, the best of the frame before, and which point of it
    int32_t m_BallBefore = kAnyBall;
    float m_NextSide = 0.0f;    // +0x30B8
    bool m_bLocksAgain = false; // +0x30C0
    Free m_FreeOfRange = Free::Nobody;
    Free m_FreeOfPicture = Free::Nobody;
    CActor::Handle m_LetGo;     // +0x2F80, who was locked before that

    // While a mark is locked: whose it is and where, for when it is gone. +0x30C4 to +0x30CC and +0x30D0.
    CActor::Handle m_MarkOf;
    tp::K_MATH::CVector m_MarkPlace;
};

} // namespace snow
