#pragma once

#include <cstdint>

#include "game/ScriptAction.h"
#include "game/StateActionBase.h"
#include "libtp/mot/Damping.h"

namespace snow
{

class ActorPlayable;

/**
 * @brief The player does what a script says: ActorPlayable::DoForScript. Class name from RTTI (vtable 0x140C93FD0).
 */
class StateActionEvent final : public StateActionBase
{
public:
    explicit StateActionEvent(ActorPlayable& Player) noexcept;

    /** @brief 0x140590660 (read). */
    void OnStart(void) override;

    /** @brief 0x140590610 (read). */
    void OnEnd(void) override;

    /** @brief 0x140590790 (read): on its way it holds the stick itself. */
    void HoldStick(void) override;

    /** @brief 0x140590A40 (read). */
    bool Update(float Seconds) override;

    /** @brief Begins what the player's script action asks for now. 0x14058FDB0 (read). */
    void Begin(void);

private:
    enum class Way : int32_t
    {
        Going = 1,
        Stopping = 2,
        Sliding = 3, // onto the spot
        There = 4,
    };

    enum class Turn : int32_t
    {
        Even = 0,     // less than 6 degrees, in a quarter of a second
        ByMotion = 1, // the motion turns it, as far as it has to
        Damped = 2,
    };

    /** @brief The player turns to a talk that has begun in the meantime, and the script lets go of them. 0x14058FA60 (read). */
    bool TryToTalk(void);

    void BeginMotion(void);
    void BeginSeek(void);
    void BeginLook(void);

    /** @brief The mode's own motions play again: standing, walking. */
    void LetFeetGoOn(void) noexcept;

    void UpdateMotion(void);

    /** @brief 0x140590F40 (read). */
    void UpdateSeek(void);
    bool UpdateLook(float Seconds);

    /** @brief 0x14058F720 (read). */
    void EndSeek(bool PutsThere);

    float GetWayLeft(void) const noexcept;

    ActorPlayable& m_Player;
    float m_Seconds = 0.0f;       // +0x1C, since it began
    bool m_bPlaysAction = false;  // +0x21
    Way m_Way = Way::Going;       // +0x24
    Turn m_Turn = Turn::ByMotion; // +0x6B7C0 of the player
    float m_TurnRate = 1.0f;      // +0x6B7C4
    float m_From = 0.0f;          // the angle or the part of the way at which an even one began: +0x40, there a matrix
    tp::K_MATH::CVector m_Start;
    tp::mot::CDampRad m_Damped; // +0x90
};

} // namespace snow
