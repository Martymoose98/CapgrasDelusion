#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "libtp/math/KMath.h"

/**
 * @brief How somebody with a program of their own moves at the moment. Retail has a class for each way (namespace and names from RTTI, the
 * base's functions at 0x140AD8420) and makes the new one over the old one; ours is one record, of which each way uses its part.
 */
namespace actor_state
{

/** @brief Retail's numbers, which the programs know: slot 10. */
enum class Kind : int32_t
{
    Base = 0,           // StateBase, before the program has asked for one; StateNone does the same
    None = 1,           // StateNone
    Reaction = 2,       // StateReaction: a motion, once
    ReactionLoop = 3,   // StateReactionLoop: again and again
    MainMove = 9,       // StateMainMove: goes along a line, as fast as its motion
    JumpEquation2D = 10, // StateJumpEquation2D
    StopLocalMatrix = 11, // StateStopLocalMatrix
    FlyMove = 12,       // StateFlyMove
    NaviMapMove = 13,   // StateNaviMapMove
    Event = 15,         // StateEvent: somebody else moves it, and its program waits
};

/** @brief The line that MainMove follows, and how it turns to it. The names in quotes are those by which the programs ask. */
struct Way
{
    tp::K_MATH::CVector m_From;                       // +0x40, "pssx" to "pssz"
    tp::K_MATH::CVector m_To = { 0.0f, 0.0f, 1.0f };  // +0x50, "psex" to "psez"
    tp::K_MATH::CVector m_Up = { 0.0f, 1.0f, 0.0f };  // +0x60, "upvx" to "upvz"
    float m_Speed = 10.0f;                            // +0x70, "sped": metres a second, out of the motion
    float m_TurnRate = 360.0f;                        // +0x74, "aspd": degrees a second at most
    bool m_bKeepsUp = true;                           // +0x78, "fuyx": its own up goes over to m_Up
    float m_TurnRadius = 0.0f;                        // +0x7C, "trad": of the curve of the last step, below 0 to the right
};

struct State
{
    Kind m_Kind = Kind::Base;
    float m_Seconds = 0.0f;         // +0x18, "time"
    bool m_bFlies = false;          // +0x1C, "ifly"
    bool m_bGoesAhead = true;       // +0x1D, "iudp": the way of the motion counts as its own
    int32_t m_Motion = -1;          // +0x20, by the programs' numbers
    float m_EndFrame = -1.0f;       // +0x30, below 0 so many before the last
    float m_BlendSeconds = 1.0f / 6.0f; // +0x34
    float m_StartFrame = 0.0f;      // +0x38, the same, and with a speed forwards the place at which the last motion is
    float m_MotionSpeed = 1.0f;     // +0x3C
    Way m_Way;

    /** @brief Whether it plays a motion by number: slot 8. */
    bool HasMotion(void) const noexcept { return m_Kind != Kind::Base && m_Kind != Kind::None && m_Kind != Kind::Event; }

    /** @brief Slot 4 for all: 0x1400E71A0, and 0x14012FD10 for who goes a way (read). A name that it does not know changes nothing. */
    void SetValue(std::string_view Name, float New) noexcept;

    /** @brief Slot 5 without what asks the motion: 0x1400E6090 and 0x1400E60D0 (read). */
    std::optional<float> GetValue(std::string_view Name, const tp::K_MATH::CMatrix& Place) const noexcept;
};

/** @brief The point for which who follows a line steers: on it, so far ahead as its smallest curve is wide. 0x140187790 (read). */
tp::K_MATH::CVector FindGoal(const tp::K_MATH::CMatrix& Place, const Way& Line) noexcept;

/**
 * @brief One step for a goal: turns to it, then goes ahead. 0x1401855E0 (read). The angle is the sine of what is left, as in retail: who
 * looks nearly away from the goal turns slowly, and not at all right away from it.
 */
tp::K_MATH::CMatrix StepTo(const tp::K_MATH::CMatrix& Place, const tp::K_MATH::CVector& Goal, const Way& How, float Seconds) noexcept;

/** @brief Whether somebody has gone past the end of the line. 0x1400E6680 (read). */
bool HasPassedEnd(const tp::K_MATH::CMatrix& Place, const Way& Line) noexcept;

/** @brief How wide the curve from one place to the other is, metres; 0 straight on, below 0 to the right. 0x1400E6340 (read). */
float GetTurnRadius(const tp::K_MATH::CMatrix& From, const tp::K_MATH::CMatrix& To) noexcept;

/** @brief One step along the line, on the height on which it is: slot 16 of StateMainMove, 0x1400E78C0 (read). */
tp::K_MATH::CMatrix StepAlong(const tp::K_MATH::CMatrix& Place, Way& Line, float Seconds) noexcept;

/** @brief The rotation goes over to that of another matrix, and the place too: 0x140102F30 (read). @param Share 0 to 1 */
tp::K_MATH::CMatrix Blend(const tp::K_MATH::CMatrix& From, const tp::K_MATH::CMatrix& To, float Share) noexcept;

} // namespace actor_state
