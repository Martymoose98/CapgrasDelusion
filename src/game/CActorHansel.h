#pragma once

#include <cstdint>

#include "game/CActorVehicle.h"
#include "game/CStateMachine.h"

enum class HanselDeed : uint8_t;

/** @brief The motions that only the classes 41 to 43 have, by their numbers. A list of 78, as for GiantMotion (measured). */
enum class HanselMotion : int32_t
{
    StabStart = 61,
    Stab = 62,
    StabEnd = 63,
    SpinStart = 64,
    Spin = 65,
    SpinEnd = 66,
    AimStart = 67,
    Aim = 68,
    AimEnd = 69,
    GuardRise = 70,
    GuardHold = 71,
    GuardFall = 72,
    HowlStart = 73,
    Howl = 74,
    HowlEnd = 75,
    Statue = 76,
    StatueWakes = 77,
    First = StabStart,
    Last = StatueWakes,
};

constexpr CActorVehicle::MotionNumber ToNumber(HanselMotion Which) noexcept
{
    return static_cast<CActorVehicle::MotionNumber>(Which);
}

/**
 * @brief One of the two bosses with a spear that fight together: classes 41 and 42, of which each knows the other one. Class name from RTTI
 * (vtable 0x140B22B50, 38 functions of its own and 20 states). The script says which part of the fight it is (message 302), and hears what
 * happens (messages 241 to 247 and 299). While one of the two holds its guard nothing hurts it; the other one fights, and they change
 * places whenever that one has lost a sixth of its life. Each part ends with a mark that has to be broken.
 */
class CActorHansel : public CActorHuman
{
public:
    static constexpr int32_t kFirstClass = 41; // the other one is 42
    static constexpr int32_t kSpearBall = 1;

    /** @brief Message 302. +0x16E58. */
    enum class Phase : int32_t
    {
        Statue = 0,
        Both = 1,
        First = 2,  // the class 41 fights, the other one guards
        Second = 3, // the class 42 fights, the other one is dead
        Over = 4,
    };

    /** @brief +0x16E5C. */
    enum class Mood : int32_t
    {
        Calm = 0,
        Guards = 1, // and does nothing else
        Rages = 2,
    };

    /** @brief 0x1401D7550 (read). */
    CActorHansel(void);

    /** @brief 162: 0x1401DADB0 (read). */
    void Begin(void) override;

    /** @brief 353: 0x14005E910 (read). The class 43 has the same. */
    bool BurnsInLight(void) const noexcept override { return false; }

    /** @brief 70: whom enemies strike. */
    uint32_t GetTargets(void) const noexcept override { return Kind_Player | Kind_Companion | Kind_Unknown10 | Kind_Unknown800; }

    /**
     * @brief The second ball is the spear, as long as it holds that before it. 212 to 214: 0x1401DA7E0, 0x1401DAAC0 and 0x1401DA520 (read)
     * ask for the two, where others have only the one of 82 to 84.
     */
    int32_t GetHitBallCount(void) const noexcept override { return CActorHuman::GetHitBallCount() + (m_bIsSpearOut ? 1 : 0); }
    float GetHitBallRadius(int32_t Ball) const noexcept override;
    tp::K_MATH::CVector GetHitBallCenter(int32_t Ball) const noexcept override;

    /** @brief 85: 0x1401DA3E0 (read): nobody aims at a statue. */
    int32_t GetAimPointCount(void) const noexcept override { return m_Phase != Phase::Statue ? CActorHuman::GetHitBallCount() : 0; }

    /** @brief 180: with 0x140199A50 (read), of its messages those of marks and the one for a blow that was turned back. */
    int32_t HandleMessage(const ActorMessage& Message) override;

    /** @brief 181: 0x1401DD490 (read): 301 names the other one, 302 the phase. */
    int32_t HandleScriptMessage(int32_t Number, int32_t Value) override;

    /** @brief 372: 0x1401DA410 (read). */
    bool HandleStateMessage(const StateMessage& Message) override { return m_Wishes.HandleMessage(Message); }

    bool IsLed(void) const noexcept override;

    // Its time runs faster than that of the others, by its mood: +0x15878.
    void PrepareExecute(float Seconds) override { CActorHuman::PrepareExecute(Seconds * m_TimeRate); }
    void UpdateModel(float Seconds) override;

    /** @brief 157: 0x1401DD730 (read). */
    bool ExecuteFourth(float Seconds) override;

    /** @brief 299: 0x1401DA330 (read): what the gauge shows is the life of both. */
    float GetLifeShare(void) const noexcept override;

    /** @brief 337: 0x1401CA010 (read). */
    bool IsStriking(void) const noexcept override;

    /** @brief 298: 0x1401DA4B0 (read). */
    bool IsGuarding(const tp::K_MATH::CVector& Way) const noexcept override;

    /** @brief 331: 0x1401D9950 (run in an emulator for each eighth of a frame). */
    bool GetAttackHits(CAttacker::Hits& Hits, MotionNumber Motion, float Frame) const override;

    /** @brief 332: 0x1401DA1E0 (run in an emulator). */
    bool GetAttackTrails(CAttacker::Trails& Trails, MotionNumber Motion) const override;
    const char* GetOwnMotionName(MotionNumber Number) const noexcept override;

    // For its states.

    CStateMachine<CActorVehicle>& GetWishes(void) noexcept { return m_Wishes; }
    bool IsFirst(void) const noexcept { return GetClassNumber() == kFirstClass; }

    /** @brief The spear is in the right hand of the first and in the left of the others. In 0x1401D84F0 (read). */
    float GetSide(void) const noexcept { return IsFirst() ? 1.0f : -1.0f; }

    /** @brief The other one, as long as it is there. +0x16E60. */
    CActorHansel* GetOther(void) const noexcept;

    Phase GetPhase(void) const noexcept { return m_Phase; }
    Mood GetMood(void) const noexcept { return m_Mood; }

    /** @brief 0x1401DD9F0 (read): with how fast it is, and its eyes. */
    virtual void SetMood(Mood New);

    /** @brief How fast its motion is when it comes nearer. In 0x1402B8F90 and 0x1402B6300 (read). */
    virtual float GetApproachSpeed(void) const noexcept;

    /** @brief Whether its guard falls when nobody is near. In 0x1402B3FF0 (read). */
    virtual bool GuardsOnlyNear(void) const noexcept { return false; }

    /** @brief From the next frame on it fights, or fights on. */
    virtual void StartBattle(HanselDeed First);

    /** @brief Whether nothing can hurt it. +0x16E51. */
    bool HasGuardUp(void) const noexcept { return m_bHasGuardUp; }
    void RaiseGuard(void) noexcept; // 0x1401D7BA0 (read)
    void LowerGuard(void) noexcept { m_bHasGuardUp = false; }

    /** @brief Whether it has lost so much that the other one is to take over: in 0x1402B8180 and 0x1401DCFC0 (read). */
    bool IsToChange(void) const noexcept;

    /** @brief Whether the spear can be hit, too. +0x16EB8. */
    void SetSpearOut(bool Value) noexcept { m_bIsSpearOut = Value; }

    /** @brief The blow that comes just now was a parry: whoever strikes hears of it as of a guard at the right moment. */
    void SetParried(void) noexcept { m_bIsParried = true; }

    /** @brief It lies there with a mark, or is on its way: no hit costs it anything. +0x150D0. */
    void SetMarked(bool Value) noexcept { m_bIsMarked = Value; }
    int32_t GetMarkDamage(void) const noexcept { return m_MarkDamage; }

    /** @brief A part of the full life, to the nearest whole number. */
    int32_t GetPartOfLife(float Part) const noexcept;

    /** @brief 387: it bleeds. */
    void Suffer(const DamageResult& Result) const;

protected:
    /** @brief 171: 0x1401DCFC0 (read). */
    bool TakeHit(DamageInfo& Hit, DamageResult& Result, int32_t Ball) override;

    /** @brief The first of it: marks, stone and the guard. @return whether that is all */
    bool MeetsNothingSoft(const DamageInfo& Hit, DamageResult& Result);

    /** @brief 0x1401DDA40 (read). */
    virtual void SetPhase(Phase New);

    /** @brief Whatever it does is over, and none of its hits kills it. The first of 0x1401DDA40. */
    void EnterPhase(Phase New);

    /** @brief The last of it: it thinks anew. */
    void ThinkAnew(void) { m_Wishes.HandleMessage({ GetHandle(), GetHandle(), StateMessage::kBackToOwnState }); }

    void SetMood(Mood New, float TimeRate) noexcept;

    /** @brief 0x1401DDCA0 (read). */
    void UpdateEyes(uint32_t Effect);

    /** @brief 0x1401D37D0 with what 0x1401DCFC0 writes into it (read). @param Percent the strength of the mark, by the full life */
    void FallToMark(const DamageResult& Result, int32_t Percent, float ShareAfterwards);

private:
    /** @brief 0x1401D96D0 (read): whether it stands between the player and the camera. */
    bool IsBeforePlayer(void) const;

    /** @brief 343: 0x1401CA060 (read): not while it strikes or lies. */
    bool CanGuard(void) const noexcept;

    CStateMachine<CActorVehicle> m_Wishes; // +0x16F58
    Handle m_Other;                        // +0x16E60
    Phase m_Phase = Phase::Both;           // +0x16E58
    Mood m_Mood = Mood::Calm;              // +0x16E5C
    int32_t m_GuardCount = 0;              // +0x16E54, how often it has raised its guard
    int32_t m_MarkDamage = 0;              // +0x150D4
    float m_TimeRate = 1.0f;               // +0x15878
    bool m_bGuardsThis = false;            // +0x16E50, the hit that comes just now
    bool m_bHasGuardUp = false;            // +0x16E51
    bool m_bIsMarked = false;              // +0x150D0 and +0x150D1
    bool m_bIsSpearOut = false;            // +0x16EB8
    bool m_bIsParried = false;             // in retail the state writes into the DamageResult
};
