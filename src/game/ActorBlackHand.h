#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

#include "game/ActionDamage.h"
#include "game/ActorActionBody.h"
#include "game/ActorSnowModel.h"
#include "game/MagicSpec.h"
#include "libtp/mot/Damping.h"

namespace snow
{

/** @brief A model whose materials come and go together, each in its own way. At +0x13F78 of a model; 0x1406A8DF0 (read). Our name. */
class MaterialFader
{
public:
    /** @param Fades have to stay */
    void Begin(const tp::fnd::RelPtr<MaterialFade>& Fades, int32_t Count) noexcept;

    /** @brief 0x1406A8D90 (read). @param Goal 0 for nothing, 1 for all of it */
    void Go(float Goal, float Frames) noexcept;

    /** @brief 0x1406A9190 (read). */
    void Update(float Seconds) noexcept { m_Time = std::min(m_Time + Seconds, m_Seconds); }

    /** @brief How much of it is there. In 0x1406A5310 (read). */
    float GetShare(void) const noexcept;

    /** @brief 0x1406A5310 (read). */
    void Apply(tp::gx::SceneMesh& Mesh) const;

private:
    const MaterialFade* m_pFades = nullptr;
    int32_t m_Count = 0;
    float m_From = 1.0f;    // +0x0C
    float m_Goal = 1.0f;    // +0x10
    float m_Seconds = 0.0f; // +0x14
    float m_Time = 0.0f;    // +0x18
};

/**
 * @brief One of the hands that come out of the book: it waits there with its fist clenched, becomes one with the others, and strikes. Class
 * name from RTTI (vtable 0x140C78F10, 303 functions, 13 of them its own). Who leads it is ActionMagicBlackHand.
 */
class ActorBlackHand final : public ActorSnowModel
{
public:
    static constexpr int32_t kMost = 5;

    /** @brief What it does. +0x1504C. */
    enum class Phase : int32_t
    {
        Appears = 0,
        Waits = 1,
        Joins = 2, // it is drawn into the one before it, and is gone
        Strikes = 3,
        Vanishes = 4,
        IsCancelled = 5,
    };

    /**
     * @brief 0x1406283D0 with 0x140627620 (read), once its model is there.
     * @param Index which one of a charge it is
     * @param Spec has to stay
     */
    void Prepare(const CActor& Master, int32_t Index, const BlackHandSpec& Spec);

    /** @brief Whether it is where the book is; else it stays where it was. 0x140628BD0 (read). */
    void SetFollowsBook(bool Value) noexcept { m_bFollowsBook = Value; }

    Phase GetPhase(void) const noexcept { return m_Phase; }

    /** @brief No more of how it appears. 0x1406273D0 (read). */
    void Wait(void) noexcept { SetPhase(Phase::Waits); }

    /** @brief 0x1406284C0 (read). */
    void Join(const command::JoinHands& How) noexcept;

    /** @brief 0x140628460 (read). @param How has to stay */
    void Strike(const command::StrikeWithHand& How) noexcept;

    /** @brief Its blow is broken off. 0x1406284F0 (read). */
    void Vanish(void) noexcept { SetPhase(Phase::Vanishes); }

    /** @brief 0x140628490 (read). */
    void Cancel(void) noexcept { SetPhase(Phase::IsCancelled); }

    /** @brief So many have become this one. 0x140627500 (read): the game stops for a moment. */
    void ShowJoined(int32_t Count);

    /** @brief 0x140628340 (read). */
    void PlayJoinSound(int32_t Count);

    /** @brief It grows to the size of so many. 0x140627570 (read). */
    void GrowTo(int32_t Count) noexcept;

    float GetSize(void) const noexcept { return m_Size.m_Value; }

    /** @brief 70: 0x140627470 (read). */
    uint32_t GetTargets(void) const noexcept override;

    /** @brief 78: 0x1406274A0 (read). */
    const CActor* GetMaster(void) const noexcept override;

    /** @brief 173: 0x1406275A0 (read): the player's own hit. */
    void OnOwnHit(CActor& Target, const DamageResult& Result, const DamageInfo& Hit) override;

    /** @brief It goes where it is led. */
    bool CollidesWithLevel(void) const noexcept override { return false; }

    /** @brief 158, with a part of 295: 0x1406277B0 (read). */
    void UpdateModel(float Seconds) override;

protected:
    /** @brief 157, in the place of 295 and 296: 0x1406277B0 and 0x140627670 (read). */
    bool ExecuteFourth(float Seconds) override;

private:
    /** @brief One of command::StrikeWithHand's. +0x150C8 and +0x15198. */
    struct Hit
    {
        const command::HandHit* m_pSpec;
        ActionDamageObject m_Object;
    };

    void SetPhase(Phase Next) noexcept;

    /** @brief What a phase begins with. @return false when it is gone */
    void BeginPhase(void);

    /** @brief @return false when it is gone */
    bool UpdatePhase(float Seconds);

    void BeginStrike(void);
    void UpdateStrike(void);
    void UpdateHits(float Seconds);

    /** @brief Smoke where the arm comes through a wall or a floor. 0x140628520 (read). */
    void UpdateSmoke(void);

    CActor::Handle m_Master;                               // +0x1509C
    int32_t m_Index = 0;                                   // +0x150A4
    const BlackHandSpec* m_pSpec = nullptr;                // +0x150A8
    const command::JoinHands* m_pJoin = nullptr;           // +0x150B0
    const command::StrikeWithHand* m_pStrike = nullptr;    // +0x150B8
    Phase m_Phase = Phase::Appears;                        // +0x1504C
    Phase m_PhaseBefore = Phase::Appears;                  // +0x15050
    bool m_bBegins = true;                                 // +0x15048 is 0
    bool m_bHasAppeared = false;                           // +0x151D8
    bool m_bFollowsBook = true;
    bool m_bHasShaken = false;
    bool m_bHasShakenPad = false;
    float m_Seconds = 0.0f;                                // +0x1505C
    float m_SizeBefore = 1.0f;                             // +0x15060
    tp::mot::CDampNo<float> m_Size{ 0.3f };                // +0x151B0
    MaterialFader m_Fader;                                 // +0x13F78
    tp::effect_lib::CEffectHandle m_Trail;                 // +0x150C0
    tp::effect_lib::CEffectHandle m_Wave;                  // +0x150C4
    std::array<tp::effect_lib::CEffectHandle, 2> m_Smoke;  // +0x15040, of the arm and of the hand
    std::vector<Hit> m_Hits;                               // +0x150D8
};

} // namespace snow
