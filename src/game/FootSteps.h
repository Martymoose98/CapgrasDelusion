#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "libtp/fnd/RelPtr.h"
#include "libtp/fwk/ActionCommandExecutor.h"

namespace snow
{

class ActorActionBody;

namespace command
{

/** @brief A foot comes down at a frame of the motion. Class name from RTTI (its Work has the vtable 0x140C23090). 0x14067B8B0 (read). */
struct FootStepReserve
{
    static constexpr uint32_t kType = 108;

    enum class Foot : uint8_t
    {
        Left = 0,
        Right = 1,
        Both = 2, // where the actor stands, along the slope
    };

    uint32_t m_Type;
    float m_Frame;                   // +0x04, from here on,
    float m_LastFrame;               // +0x08, and from there not any more: a motion that has jumped over it takes no step
    tp::fnd::RelPtr<char> m_Effects; // +0x0C, sets of ground_material_app.bxon: "nier010_foot_eff_walk"
    tp::fnd::RelPtr<char> m_Sounds;  // +0x10
    tp::fnd::RelPtr<char> m_Prints;  // +0x14, "nier010_foot_step_default_l"
    uint8_t m_Scope;                 // +0x18: 0 goes with the action, 1 with the state
    Foot m_Foot;                     // +0x19
    uint8_t m_bPrints;               // +0x1A
    uint8_t m_bAlwaysEffects;        // +0x1B, also in maps whose script has switched off the effects of feet
};

static_assert(offsetof(FootStepReserve, m_Scope) == 0x18 && sizeof(FootStepReserve) == 28);

} // namespace command

/** @brief The steps that are still to come: snow::command::FootStepReserve::Work. */
class FootStepWork
{
public:
    void Add(const command::FootStepReserve& Step) { m_Steps.push_back(&Step); }

    /** @brief After the commands of a frame. 0x140556700 (read). */
    void Update(ActorActionBody& Actor);
    void Clear(void) noexcept { m_Steps.clear(); }

private:
    std::vector<const command::FootStepReserve*> m_Steps;
};

/** @brief Puts the command into the table by type. */
void AddFootStepCommands(std::span<tp::fwk::ActionCommandExecutorBase::Handler> Handlers) noexcept;

} // namespace snow
