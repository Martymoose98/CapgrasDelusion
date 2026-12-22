#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include "game/ActionCommands.h"
#include "game/StateActionBase.h"

namespace snow
{

/**
 * @brief A state made of a chain of actions: <name>_begin, <name>_exec_01, _exec_02 and so on, <name>_end_01. Flags of the actions lead on
 * to the next one, or the end of an action does. Class name from RTTI (vtable 0x140C2DC78).
 */
class StateActionSequential : public StateActionBase
{
public:
    StateActionSequential(ActorActionBody& Actor, std::string Name) : StateActionBase(Actor), m_Name(std::move(Name)) {}

    /** @brief 0x140597FA0 (read). */
    void OnStart(void) override;

    /** @brief 0x140598000 (read). */
    bool Update(float Seconds) override;

    /** @brief 0x14059A1C0 (read). */
    void OnOwnHit(const CActor& Target, const DamageResult& Result, const DamageInfo& Hit) override;

protected:
    enum class Part : int32_t
    {
        Begin = 0,
        Exec = 1,
        End = 2,
        None = 3, // the actor has none of the actions that would come next
    };

    void SetName(std::string Name) { m_Name = std::move(Name); }

    /** @brief In the air it looks for its actions with "_a" at the end first. +0xC0. */
    void SetHasActionsInAir(bool Value) noexcept { m_bHasActionsInAir = Value; }

    /** @brief 15 to 17: one frame of a part, before its flags are asked for. */
    virtual void UpdatePart(float /*Seconds*/) {}

    /** @brief 18: the next part, or the one after that when there is no action for it. 0x140599520 and 0x140597CC0 (read). */
    virtual void StartPart(Part Next);

    Part GetPart(void) const noexcept { return m_Part; }

    /** @brief Without the part that begins it. +0x70. */
    void SetBeginsInMiddle(bool Value) noexcept { m_bBeginsInMiddle = Value; }

private:
    /** @brief The part that has to begin now, if any: a flag, the stick or the end of the action asks for it. 0x140598D80, 0x140599960 and
     * 0x1405997B0 (read). */
    std::optional<Part> FindNextPart(void) noexcept;

    /** @brief Whether what a flag from Flag_MetExec to Flag_ReleasedExec waits for is there. 0x14059AFF0 to 0x14059B510 (read). */
    bool IsThere(uint8_t Exec, const command::RaiseFlag& Raised) const noexcept;

    /** @brief The same for a flag that may not be up, or may be there to be taken back. */
    bool HasCondition(uint8_t Exec, uint8_t Flag) noexcept;

    /** @brief 0x14059A050 (read), without the conditions for the stick's direction. */
    bool HasStick(uint8_t Flag, bool IsOut) const noexcept;

    std::string m_Name;        // +0x80
    Part m_Part = Part::Begin; // +0x400 of the controller
    int32_t m_Number = 0;      // +0xC4, of the action
    int32_t m_NextNumber = 0;  // +0xC8, that a flag has asked for
    bool m_bBeginsInMiddle = false;  // +0x70
    bool m_bHasActionsInAir = false; // +0xC0
    bool m_bHasMet = false;       // +0xD1
    bool m_bHasMetTarget = false; // +0xD2
};

} // namespace snow
