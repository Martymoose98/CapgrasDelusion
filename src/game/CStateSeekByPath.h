#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "game/CStateMachine.h"
#include "game/PathGraph.h"
#include "libtp/math/KMath.h"
#include "libtp/mot/Damping.h"

class CActorVehicle;

/**
 * @brief Goes to a point of the net of paths, along its stretches and round its corners. Class name from RTTI:
 * CStateSeekByPath_Human<CActorHumanNpc> (vtable 0x140B280F8). Not built: two who agree on how to pass each other, and doors (its numbers 5
 * to 7, and the messages 0x40 to 0x42).
 */
class CStateSeekByPath_Human final : public CState<CActorVehicle>
{
public:
    CStateSeekByPath_Human(const PathGraph& Net, uint32_t Goal, bool Runs) noexcept : m_Net(Net), m_Goal(Goal), m_bRuns(Runs) {}

    /** @brief 0x1401EEAA0 (read): every other time they stand a while first. */
    void Enter(CActorVehicle& Who) override;

    /** @brief 0x1401ED2B0, 0x1401EDD70 and 0x1401EDB00 (read). It is over when they are there, or when there is no way. */
    bool Execute(CActorVehicle& Who, float Seconds) override;

    /** @brief 0x1401F0CE0 (read). */
    void LastUpdate(CActorVehicle& Who) override;

    /** @brief 2: 0x1401EEB90 (read): others have to go round them again. */
    void Exit(CActorVehicle& Who) override;

    /**
     * @brief 5: 0x1401EF0C0 (read). Whoever has the player in front of them stops, and then thinks about the way anew. With anybody else in
     * front they go through everybody for three seconds.
     */
    bool HandleMessage(CActorVehicle& Who, const StateMessage& Message) override;

private:
    /** @brief +0x50. */
    enum class Doing : int32_t
    {
        Plans = 0,
        Stands = 1,
        Turns = 2,
        Goes = 3,
        GoesBack = 4, // to the line, from beside it
        RoundsCorner = 8,
        JoinsLine = 9,
    };

    /** @brief From one point to the next, on the ground. In retail two points and whether the height counts: 0x1402ABFC0 (read). */
    struct Line
    {
        tp::K_MATH::CVector m_From;
        tp::K_MATH::CVector m_To;
        float m_FromRadius = 0.0f;
        float m_ToRadius = 0.0f;

        tp::K_MATH::CVector GetNearest(const tp::K_MATH::CVector& Place) const noexcept; // 0x1402AD250
        float GetDistance(const tp::K_MATH::CVector& Place) const noexcept;              // 0x1402AD140
        tp::K_MATH::CVector GetDirection(void) const noexcept;                           // 0x1402AD6F0
        bool IsAtBegin(const tp::K_MATH::CVector& Place) const noexcept;                 // 0x1402AD9B0
        bool IsAtEnd(const tp::K_MATH::CVector& Place) const noexcept;                   // 0x1402AD8F0
    };

    /** @brief The way to the goal. False if there is none. The number 0 in 0x1401ED2B0 (read). */
    bool Plan(const CActorVehicle& Who);

    bool HasNext(void) const noexcept { return m_Next < m_Way.size(); }
    Line GetNext(void) const noexcept;
    void Advance(void) noexcept;

    /** @brief What to do where they are. 0x1401EC7F0 (read). */
    void Choose(const CActorVehicle& Who);

    /** @brief 6: 0x1401F09B0 (read). @param Seconds how long they stand */
    void Begin(CActorVehicle& Who, Doing What, float Seconds = 0.0f);

    /** @brief 7: 0x1401EF820 (read): in a curve to the line m_Corner. @return whether they are on it */
    bool FollowCorner(CActorVehicle& Who);

    void GoOn(CActorVehicle& Who);
    void RoundCorner(CActorVehicle& Who);

    const PathGraph& m_Net;
    uint32_t m_Goal;                                      // +0x48
    bool m_bRuns;                                         // +0x28
    Doing m_Doing = Doing::Plans;                         // +0x50
    std::vector<uint32_t> m_Way;                          // +0x90
    size_t m_Next = 0;                                    // +0x58
    Line m_Line;                                          // +0x60
    Line m_Corner;                                        // +0x78
    bool m_bGlides = false;                               // +0xB20: the goal goes over from the last one
    tp::mot::CDampNo<tp::K_MATH::CVector> m_Ahead{ 0.04f }; // +0xB30, where they are heading
    float m_ThroughSeconds = 0.0f; // +0xB80, that they still go through others
    float m_Frames = 0.0f;
};
