#pragma once

#include <cstdint>
#include <vector>

#include "game/CActor.h"
#include "libtp/effect_lib/CEffect.h"

/** @brief A mark on the body of somebody large, which the player has to break before its time is over. 96 bytes in retail. */
struct ActionMarker
{
    /** @brief How large the ring round it is on the screen. +0x40; the names are those of the labels of the older gauge. */
    enum class Size : int32_t
    {
        Small = 1,
        Middle = 2,
        Large = 3,
        Smallest = 4,
    };

    int32_t m_Part = 0;            // +0x00, the numbered place of the model where it is
    float m_Radius = 0.0f;         // +0x04, metres
    tp::K_MATH::CVector m_Offset;  // +0x10, along the axes of the place
    Size m_Size = Size::Small;     // +0x40
    int32_t m_Life = 0;            // +0x44; without any it is broken
    int32_t m_MaxLife = 0;         // +0x48

    // It shakes for a moment when it is hit.
    tp::K_MATH::CVector m_Shake;   // +0x20
    float m_ShakeSeconds = 0.0f;   // +0x30, what is left of that
    float m_ShakeSide = 0.0f;      // +0x34 and +0x38, 1 or -1
    float m_ShakeUp = 0.0f;

    tp::effect_lib::CEffectHandle m_Effect; // +0x4C
};

/**
 * @brief The marks of the one who has some at the moment. In retail the object at 0x1411A4240, without type information; the name is ours,
 * after the states that ask for it (CStateActionMarker_Giant). An actor of its own takes the hits: CActorCADummy. Not built: marks that
 * only blows or only magic can break (+0x3C), several that end all together, and what the finishing blow of a companion does.
 */
class ActionMarkers
{
public:
    static ActionMarkers& GetInstance(void);

    /** @brief One more, before Start. 0x14036C660 (read). @return its number */
    int32_t Make(const ActionMarker& New);

    /** @brief From now on the time runs, longer on easy. 0x14036F580 (read). */
    void Start(CActor& Whose, float Seconds);

    /** @brief Damage from before: it has at least 1 left. 0x14036F040 (read). */
    void SetLife(int32_t Marker, int32_t Life) noexcept;

    /** @brief 0x14036CF10 (read). */
    void End(void);

    /** @brief 0x14036E820 (read). */
    bool IsOn(const CActor& Whose) const noexcept { return !m_Markers.empty() && m_Whose == Whose.GetHandle(); }

    /** @brief 0x14036EA80 with 0x14036CC70 (read): only the player's hits count, by their strength. @return whether it did */
    bool TakeHit(int32_t Marker, const DamageInfo& Hit);

    /** @brief 0x14036D220 (read). @param Seconds by the clock of the fight */
    void Update(float Seconds);

    /** @brief Where one is. 0x14036DE60 (read). */
    tp::K_MATH::CMatrix GetPlace(const ActionMarker& Which) const noexcept;

    const std::vector<ActionMarker>& GetMarkers(void) const noexcept { return m_Markers; }

    /** @brief Who bears the marks, or null. */
    const CActor* FindWhose(void) const noexcept { return CActor::Find(m_Whose); }

    /** @brief Who is there to be hit in the place of the bearer. */
    CActor::Handle GetDummy(void) const noexcept { return m_Dummy; }

    /** @brief How much of the time is over, 0 to 1. */
    float GetTimeShare(void) const noexcept { return m_Seconds > 0.0f ? 1.0f - m_SecondsLeft / m_Seconds : 0.0f; }

    /** @brief Without a word to anybody, at the end of a map. */
    void Clear(void) noexcept;

private:
    /** @brief 0x14036CC70 (read). */
    void Break(ActionMarker& Which);

    std::vector<ActionMarker> m_Markers; // +0x40
    CActor::Handle m_Whose;              // +0x04
    CActor::Handle m_Dummy;              // +0x1C
    float m_Seconds = 0.0f;              // +0x14
    float m_SecondsLeft = 0.0f;          // +0x18
};

/**
 * @brief Whom the player strikes when they strike a mark: nobody is seen, but it can be aimed at, and its balls are the marks. Class name
 * from RTTI (vtable 0x140B103B8, 20 functions of its own).
 */
class CActorCADummy final : public CActor
{
public:
    /** @brief 162: 0x14036E980 (read). */
    CActorCADummy(void);

    /** @brief Whoever bears the marks: +0x1EC (read), the slot (inferred). */
    const CActor* GetMaster(void) const noexcept override { return ActionMarkers::GetInstance().FindWhose(); }

    /** @brief 18: 0x14036E810 (read): not unless somebody asks for it. */
    bool IsShieldedByWalls(void) const noexcept override { return false; }

    /** @brief 82 to 84: 0x14036DAC0, 0x14036DAD0 and 0x14036DA20 (read). */
    int32_t GetHitBallCount(void) const noexcept override;
    float GetHitBallRadius(int32_t Ball) const noexcept override;
    tp::K_MATH::CVector GetHitBallCenter(int32_t Ball) const noexcept override;

protected:
    /** @brief 171: 0x14036EA80 (read). */
    bool TakeHit(DamageInfo& Hit, DamageResult& Result, int32_t Ball) override;
};
