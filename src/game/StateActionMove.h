#pragma once

#include <cstdint>
#include <string>

namespace snow
{

class ActorActionBody;

/** @brief What an actor does with its feet. Retail's numbers. +0x438 of the controller. */
enum class MoveMode : int32_t
{
    Stand = 0,
    Walk = 1,
    Run = 2,
    Dash = 3,
    Brake = 4,
    Jump = 5,
    SecondJump = 6,
    Fall = 7,
    Land = 8,
};

/** @brief What the stick asks for, and how somebody was moving when they left the ground. */
enum class MoveKind : int32_t
{
    None = 0,
    Walk = 1,
    Run = 2,
    Dash = 3,
    Unknown = 4, // nobody has left the ground
};

/** @brief Whether the stick's length decides between walking and running. +0x3D0 of the controller. */
enum class MoveSetting : uint8_t
{
    Walk = 0,
    Run = 1,
    Dash = 2,
    ByStick = 3,
};

/**
 * @brief What the states of an actor share. Class name from RTTI; it is at +0x15CB8 of the actor. Built so far: what standing, moving and
 * jumping need, for one state.
 */
struct ActionStateController
{
    static constexpr int32_t kFront = 0; // the side to which it goes: also 1 back, 2 left, 3 right, for one that keeps an eye on somebody

    MoveKind m_Kind = MoveKind::None;             // +0x3A0, what the stick asks for, and
    float m_KindTime = 0.0f;                      // +0x3A8, for how long
    bool m_bIsBeginning = false;                  // +0x3B3, the first action of walking or running goes on
    MoveSetting m_Setting = MoveSetting::ByStick; // +0x3D0
    uint16_t m_MayBeCut = 0;                      // +0x3D4, a bit for each mode
    int32_t m_Side = kFront;                      // +0x434
    MoveMode m_Mode = MoveMode::Stand;            // +0x438
    MoveMode m_PreviousMode = MoveMode::Stand;    // +0x43C
    float m_ModeTime = 0.0f;                      // +0x440
    bool m_bHasJumpedTwice = false;               // +0x451
    bool m_bJumpBegins = false;                   // +0x452, still with both feet on the ground
    bool m_bFallsDeep = false;                    // +0x453
    bool m_bLandsGoingOn = false;                 // +0x454
    float m_JumpSpeed = 0.0f;                     // +0x468
    int32_t m_JumpCount = 0;                      // +0x470
    MoveKind m_JumpedFrom = MoveKind::Unknown;    // +0x4B0
    bool m_bMoveMayBegin = false;                 // +0x4C0
};

/**
 * @brief Standing, walking, running, jumping, falling and landing: which it is now, and the action for it. Class name from RTTI, where most
 * of this belongs to its base StateActionGlobal, and StateActionMove adds turning round on the spot. Not built: that, and the dash.
 */
class StateActionMove
{
public:
    explicit StateActionMove(ActorActionBody& Actor) noexcept : m_Actor(Actor) {}

    StateActionMove(const StateActionMove&) = delete;
    StateActionMove& operator=(const StateActionMove&) = delete;

    /** @brief 4: the state begins. 0x1406A3000 (read), for one that has stood before. */
    void Start(void);

    /** @brief 7: 0x1406A3850 and 0x1406A1EC0 (read). */
    void Update(float Seconds);

private:
    // Each begins a mode. Anew: even if it goes on already. 0x1406A1080, 0x1406A1370, 0x1406A0EB0, 0x1406A1210, 0x1406A0780, 0x1406A0370,
    // 0x1406A0580 and 0x1406A09A0 (read).
    void StartStand(bool Anew);
    void StartWalk(int32_t Side, bool Begins);
    void StartRun(int32_t Side, bool Begins);
    void StartBrake(bool Anew);
    void StartJump(bool Begins, bool Anew);
    void StartSecondJump(void);
    void StartFall(bool Anew);
    void StartLand(bool Anew);

    /** @brief The button and the moment the feet leave the ground. True when a jump has begun. 0x14069FEE0 (read). */
    bool UpdateJump(void);

    /** @brief On the ground: what the stick asks for. 0x1406A1640 (read). */
    void UpdateMode(float Seconds);
    void StopMoving(bool MayBrake);

    void SetMode(MoveMode Mode) noexcept;
    void Play(const std::string& Name);

    ActorActionBody& m_Actor;
    bool m_bHasBegun = false;  // +0x18 of retail's: the state goes on, and nothing has to be begun again
    bool m_bKeepsJump = false; // +0x20
};

} // namespace snow
