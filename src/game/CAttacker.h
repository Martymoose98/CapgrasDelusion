#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "game/BladeTrail.h"
#include "libtp/effect_lib/CEffect.h"
#include "libtp/math/KMath.h"

class CActorVehicle;

/** @brief One hit of an enemy's blow in one frame of its motion, as its class describes it. 128 bytes in retail; the names are ours. */
struct EnemyHit
{
    static constexpr int32_t kNoPart = -1;
    static constexpr int32_t kNoHit = -1;

    uint32_t m_Flags = 0; // DamageFlag
    int32_t m_Kind = 2;
    int32_t m_Life = 1;
    int32_t m_Endurance = 1;
    int32_t m_Guard = 1;
    float m_ThrowForce = 0.5f; // +0x14
    float m_Bonus = 0.0f;

    // Balls in a row from one numbered place of the model to another, each touching the next; or one ball at the first place.
    int32_t m_FirstPart = kNoPart; // +0x24; without one it is the middle of the body
    int32_t m_LastPart = kNoPart; // the same as the first or none for the one ball
    int32_t m_BallCount = 0;
    float m_Radius = 0.0f; // of the one ball

    tp::K_MATH::CVector m_Direction; // +0x40, where it pushes, in the world; without one ahead
    tp::K_MATH::CVector m_Offset;    // +0x50, of the one ball, along the axes of the first place
    int32_t m_SameBlowAs = kNoHit;   // +0x60, one of the others that come before it: nobody is hit by both

    // It is another blow from this frame on, though the hit goes on: +0x6C. Or again and again by chance, once in so many seconds: +0x68.
    float m_NewBlowAt = -1.0f;
    float m_NewBlowEvery = 0.0f;
};

/** @brief An effect that goes along with a blow, as its class describes it. 240 bytes in retail; the names are ours. */
struct EnemyTrail
{
    uint32_t m_Effect = 0;                  // by its number; 0 for none
    int32_t m_FirstPart = EnemyHit::kNoPart; // +0x04, a numbered place of the model; without one its feet
    int32_t m_LastPart = EnemyHit::kNoPart;  // +0x08, another one, when it is a stripe between two
    float m_From = -1.0f;                   // +0x10, a frame of the motion; below 0 it is there at once,
    float m_To = -1.0f;                     // +0x14, and as long as the blow
    float m_Size = 1.0f;                    // +0x0C
};

/**
 * @brief Makes the hits of what an enemy strikes with. Class name from RTTI. An enemy has no file for that, unlike the player: its class is
 * asked in every frame, and as long as it answers with a hit it is one and the same blow.
 */
class CAttacker
{
public:
    static constexpr size_t kHits = 4;

    using Hits = std::array<EnemyHit, kHits>;
    using Trails = std::array<EnemyTrail, kHits>;

    ~CAttacker(void) { StopTrails(); }

    /** @brief A row of what a class says of its trails. */
    struct TrailOfMotion
    {
        int32_t m_Motion;
        EnemyTrail m_Trail;
    };

    /** @brief Those of one motion out of all of a class. @return whether there are some */
    static bool FindTrails(std::span<const TrailOfMotion> Rows, int32_t Motion, Trails& Found) noexcept;

    /** @brief From now on the motion strikes, until it is over. +0x10. */
    void Start(void) noexcept
    {
        StopTrails();
        m_bIsOn = true;
        m_FrameBefore = 0.0f;
    }

    /** @brief 0x1402A9E80 (read). */
    void Stop(void) noexcept
    {
        StopTrails();
        m_bIsOn = false;
    }

    bool IsOn(void) const noexcept { return m_bIsOn; }

    /** @brief Once a frame, before DamageMan::Execute. 0x1402A8560 with 0x1402A7A20 (read), but for bullets. */
    void Update(CActorVehicle& Who, float Seconds);

private:
    /** @brief An effect that is there, with its row. */
    struct OwnTrail
    {
        EnemyTrail m_Row;
        tp::effect_lib::CEffectHandle m_Effect;
        BladeTrail m_Blade;
        bool m_bIsThere = false;
    };

    static void Add(CActorVehicle& Who, const EnemyHit& Hit, uint32_t Blow);

    /** @brief 0x1402A88E0 with 0x1402A9F00 (read), but for sounds, which no class that is built has there. */
    void UpdateTrails(const CActorVehicle& Who, int32_t Motion, float Before, float Frame, float Seconds);
    void StopTrails(void) noexcept;
    static void StopTrail(OwnTrail& Which) noexcept;

    bool m_bIsOn = false;
    float m_FrameBefore = 0.0f;
    std::array<uint32_t, kHits> m_Blows = {}; // +0x48
    std::array<OwnTrail, kHits> m_Trails;     // +0x60
    int32_t m_TrailMotion = -1;               // +0x450, the motion that they belong to
};
