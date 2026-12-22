#pragma once

#include <deque>
#include <optional>

#include "game/PlayerSpec.h"
#include "game/StateActionBase.h"
#include "game/StateActionTurn.h"

namespace snow
{

/**
 * @brief Where the stick has been, to find out that it was thrown to the other side. The name is ours; retail's keeps the last 60 frames in
 * a list (0x1406AB4D0, 0x1406AAEE0, 0x1406AAB20; read).
 */
class StickHistory
{
public:
    void Clear(void) noexcept { m_Samples.clear(); }

    /** @param Counts whether somebody could turn round from here. */
    void Add(const StickInput& Stick, float Speed, bool Counts, float Seconds);

    /** @brief The latest throw, if there is one: through the middle, in the time and at the speed that Stage gives. */
    std::optional<StickThrow> Find(const RunStage& Stage, float LeastLength) const noexcept;

private:
    struct Sample
    {
        StickInput m_Stick;
        double m_Time;
        float m_Speed;
        bool m_bCounts;
    };

    static constexpr size_t kSamples = 60;

    std::deque<Sample> m_Samples; // the latest one first
    double m_Time = 0.0;
};

/**
 * @brief Moving about: what an actor does when nothing else goes on. The modes are StateActionGlobal's; this one sees that it turns round, and
 * that a long run becomes a dash. Class name from RTTI (vtable 0x140C93E98). Not built: magic and changing the weapon on the way.
 */
class StateActionMove final : public StateActionBase
{
public:
    using StateActionBase::StateActionBase;

    /** @brief 4 and 5: 0x1406A3000 and 0x1406A2E20 (read). */
    void OnStart(void) override;
    void OnEnd(void) override;

    /** @brief 7: 0x1406A3850 (read). */
    bool Update(float Seconds) override;

    /** @brief 11: 0x1406A2A10 (read). */
    void LastUpdate(float Seconds) override;

private:
    /** @brief 14 and 15: 0x1406A34C0 and 0x1406A2670 (read). */
    template <typename Turn>
    void LookForTurn(StickHistory& History, const RunStage& Stage, bool IsMoving, bool IsOn, float Seconds);

    StickHistory m_RunHistory;  // +0x18
    StickHistory m_DashHistory; // +0xBA0
    bool m_bShowsFast = false;  // +0x1729
};

} // namespace snow
