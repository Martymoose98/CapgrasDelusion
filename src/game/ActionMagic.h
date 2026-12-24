#pragma once

#include <cstdint>
#include <vector>

#include "game/AttackKey.h"
#include "game/CActor.h"
#include "game/MagicSpec.h"
#include "libtp/math/KMath.h"
#include "libtp/mot/Damping.h"

namespace snow
{

class ActorPlayable;

namespace command
{
struct JoinHands;
struct StrikeWithHand;
}

/**
 * @brief A magic of the book, from when its button goes down until its last shot is over. Class name from RTTI (vtable 0x140C19E70, 22
 * functions); the number behind a function is its place in the vtable, the names are ours.
 */
class ActionMagicBase
{
public:
    /** @brief +0x24. */
    enum class State : int32_t
    {
        Held = 0,     // charges
        LetGo = 1,    // waits until the player's action says that it is time
        Shoots = 2,
        Ends = 3,
        None = 5,
    };

    /** @brief What an action's flag tells it. The numbers are those of command::RaiseFlag. */
    enum Message : uint8_t
    {
        Message_Drop = 135,  // the lances are gone
        Message_Shoot = 136, // Flag_MagicShoots
        Message_Fly = 139,   // Flag_LanceFlies, with how fast one follows the other
    };

    ActionMagicBase(ActorPlayable& Player, Wish Which) noexcept : m_Player(Player), m_Wish(Which) {}
    virtual ~ActionMagicBase(void) = default;

    ActionMagicBase(const ActionMagicBase&) = delete;
    ActionMagicBase& operator=(const ActionMagicBase&) = delete;

    /** @brief 1: 0x140567310 (read). False without its numbers. */
    virtual bool Begin(void) = 0;

    /** @brief 2: the book goes back to the player's side. 0x140566D10 (read). */
    virtual void End(void);

    /** @brief 5: once a frame, when everybody is where they will be drawn. 0x1405671D0 (read). */
    virtual void LastUpdate(void);

    /** @brief 7: 0x140566F50 (read): it charges as long as the magic power is enough for a step more. */
    virtual void Update(float Seconds);

    /** @brief 9: 0x140566B90 (read), but for the sound of charging. */
    virtual void SetState(State Next);
    State GetState(void) const noexcept { return m_State; }

    /** @brief 10: one step more, which costs something, too. 0x1405670D0 (read). */
    virtual void OnStep(bool IsLast);

    /** @brief 11: 0x140567110 (read). */
    virtual void OnMessage(uint8_t Message, float Value);

    /** @brief The same function, for the commands that only the hands know. */
    virtual void OnJoin(const command::JoinHands& /*How*/) {}
    virtual void OnStrike(const command::StrikeWithHand& /*How*/) {}

    /** @brief 3: another one begins, or the action is cut short. 0x140566B80 (read). */
    virtual void OnInterrupt(void) { SetState(State::Ends); }

    /** @brief 12: how far it is charged. 0x140566DD0 (read). */
    int32_t GetSteps(void) const noexcept { return CountSteps(m_pHead, m_ChargeSeconds, m_MostSteps); }
    static int32_t CountSteps(const MagicHead* pHead, float Seconds, int32_t Most) noexcept;

    /** @brief 16: whether the player stands there and charges meanwhile. 0x14053BF30 (read). */
    virtual bool ChangesStance(void) const noexcept { return m_State == State::Held; }

    /** @brief 17: whether another one of the same kind may take its place. 0x14053BF20 (read). */
    bool MayBeReplaced(void) const noexcept { return m_State != State::Held; }

    /** @brief The angles of a direction: x down from level, y to the left of the world's z. 0x1406DB8C0 and 0x1406DBD30 (read). */
    static tp::K_MATH::CVector GetAnglesOf(const tp::K_MATH::CVector& Direction) noexcept;

    Wish GetWish(void) const noexcept { return m_Wish; }
    bool IsOver(void) const noexcept { return m_bIsOver; }

    /** @brief The button has only been touched: that is the quick form of a magic. 0x140566F20 (read). */
    bool IsQuick(void) const noexcept;

    /** @brief It does not wait for the button to be let go: it began in a blow, or the button was up again at once. +0x49. */
    void SetHasty(bool Value) noexcept { m_bIsHasty = Value; }
    bool IsHasty(void) const noexcept { return m_bIsHasty; }

    /** @brief What a charge has set aside of the magic power. +0x60 and +0x64 of CPlayerParam. */
    float GetSetAside(void) const noexcept { return m_SetAside; }

    /**
     * @brief How many steps it can have in all, once something is set aside and until it is over, and what one costs. +0x24 and +0x20 of
     * CPlayerParam.
     */
    int32_t GetMostSteps(void) const noexcept { return m_StepsToShow; }
    float GetStepCost(void) const noexcept { return m_pHead != nullptr ? m_pHead->m_StepCost : 0.0f; }

protected:
    static constexpr float kFramesPerSecond = 60.0f;
    static constexpr float kSecondsPerFrame = 1.0f / kFramesPerSecond;

    bool IsPausing(void) const noexcept { return m_bIsPausing; }

    /** @brief Takes magic power, less by words on weapons; those are not built. 0x140406F70 (read). */
    void Pay(float Cost) const;

    /** @brief What the first step costs is set aside; it is paid when the magic is let go. 0x1405673C0 (read). */
    void SetAside(int32_t Steps) noexcept
    {
        m_SetAside = m_pHead != nullptr ? m_pHead->m_Cost : 0.0f;
        m_StepsToShow = Steps;
    }

    /** @brief The attack with magic, for the strength of its shots. 0x1406B4160 with 0x140406FC0 (read), but for words. */
    float GetStrength(float Share) const;

    ActorPlayable& m_Player;
    const MagicHead* m_pHead = nullptr; // +0x18
    bool m_bIsOver = false;             // +0x30
    float m_Seconds = 0.0f;             // +0x44, until the next shot, or the end

private:
    Wish m_Wish;                      // +0x10
    State m_State = State::None;      // +0x24
    State m_Before = State::None;     // +0x28
    bool m_bIsPausing = false;        // +0x31, before the charge begins
    bool m_bCharges = true;           // +0x33
    bool m_bIsHasty = false;          // +0x49
    float m_SetAside = 0.0f;
    int32_t m_StepsToShow = 0;
    float m_ChargeSeconds = 0.0f;     // +0x38
    float m_HeldSeconds = 0.0f;       // +0x3C
    int32_t m_MostSteps = -1;         // +0x40, below 0 as many as there are
};

/**
 * @brief The dark blast: one shot after the other while the button is down, and a stronger one when it is let go after a second. Class name
 * from RTTI (vtable 0x140C19F28).
 */
class ActionMagicBlackBullet final : public ActionMagicBase
{
public:
    explicit ActionMagicBlackBullet(ActorPlayable& Player) noexcept;

    bool Begin(void) override;                             // 0x140567F60 (read)
    void LastUpdate(void) override;                        // 0x1405679E0 (read)
    void Update(float Seconds) override;                   // 0x140567790 (read)
    void SetState(State Next) override;                    // 0x140567560 (read)
    void OnStep(bool IsLast) override;                     // 0x140567950 (read)
    void OnMessage(uint8_t Message, float Value) override; // 0x140567980 (read)
    bool ChangesStance(void) const noexcept override { return false; }

    /** @brief How far away the ground must be, for a shot that looks so far down. In 0x140568C90 (read). */
    static float GetGroundReach(const GroundReach& Reach, float Pitch) noexcept;

    /** @brief Not further than Most to a side of Middle. In 0x140568C90 (read). */
    static float LimitYaw(float Yaw, float Middle, float Most) noexcept;

private:
    /** @brief Numbers of what it shoots, for DamageInfo::m_Number. */
    enum class ShotNumber : int32_t
    {
        First = 6,
        Next = 7,
        Charged = 8,
    };

    /** @brief 0x140568C90 (read), but for the map seen from above or from the side, and whom it finds instead of the ground. */
    void Aim(float Seconds);

    void Shoot(bool IsFirst);  // 0x140568450 (read), but for those maps
    void ShootCharged(void);   // 0x140568030 (read), but for those maps
    void Fire(int32_t Row, ShotNumber Number, int32_t Unknown28, const tp::K_MATH::CMatrix& Place, const char* Effect);

    const BlackBulletSpec* m_pSpec = nullptr;    // +0xB0
    bool m_bHasShot = false;                     // +0xB8, the first one, or the charged one
    bool m_bHasAimed = false;                    // +0x11C, the other way round
    tp::K_MATH::CMatrix m_Muzzle;                // +0xEC
    tp::mot::CDampRad m_Pitch;                   // +0x120
    tp::mot::CDampRad m_Yaw;                     // +0x148
};

class BlackLance;

/**
 * @brief The dark lance: a lance for the start and one more for each second, in half a circle round the book; let go, the circle turns and
 * each flies when it looks ahead. Class name from RTTI (vtable 0x140C19FE0).
 */
class ActionMagicBlackLance final : public ActionMagicBase
{
public:
    /** @brief And that is one more than there are steps. */
    static constexpr int32_t kLast = 7;

    explicit ActionMagicBlackLance(ActorPlayable& Player) noexcept;

    bool Begin(void) override;                             // 0x1405771C0 (read)
    void End(void) override;                               // 0x140574B30 (read)
    void LastUpdate(void) override;                        // 0x1405761F0 (read)
    void Update(float Seconds) override;                   // 0x140575F40 (read)
    void SetState(State Next) override;                    // 0x140574870 (read)
    void OnStep(bool IsLast) override;                     // 0x140575340 (read)
    void OnMessage(uint8_t Message, float Value) override; // 0x140575EA0 (read)

    /**
     * @brief How far a lance is turned out of the way ahead: to the side of the book, and less the longer they fly already. In 0x140574270
     * (read). @param Time below 0 for lances that wait @return radians, 0 for one whose turn it is
     */
    static float GetAngle(const BlackLanceSpec& Spec, int32_t Index, bool IsRight, float Time) noexcept;

    /** @brief Where a lance is that is turned so far. In 0x140574270 (read). @param Circle its middle, and how it looks */
    static tp::K_MATH::CMatrix GetPlace(const BlackLanceSpec& Spec, const tp::K_MATH::CMatrix& Circle, float Angle) noexcept;

private:
    struct Waiting
    {
        int32_t m_Index;
        CActor::Handle m_Lance;
    };

    static BlackLance* Find(const Waiting& Which) noexcept;

    void MoveCircle(void); // 0x140577E70 (read)
    void Aim(float Seconds); // 0x140572D00 (read), but for the same as with the blast
    void AddLance(void);   // 0x140574B80 (read)
    void PlaceLances(void); // 0x1405779F0 (read)
    void DropLances(void); // 0x1405764B0 (read)

    const BlackLanceSpec* m_pSpec = nullptr;    // +0xB0
    tp::K_MATH::CMatrix m_Circle;               // +0xB8
    tp::K_MATH::CVector m_Direction;            // +0xE8, where they fly to
    bool m_bHasAimed = false;                   // +0xF4, the other way round
    tp::mot::CDampRad m_Pitch;                  // +0xF8
    tp::mot::CDampRad m_Yaw;                    // +0x120
    bool m_bFly = false;                        // +0x154
    float m_FlyTime = 0.0f;                     // +0x158
    float m_FlyRate = 1.0f;                     // +0x15C
    bool m_bIsRight = false;                    // +0x20
    std::vector<Waiting> m_Lances;              // +0x1B8
};

} // namespace snow
