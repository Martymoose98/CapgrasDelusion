#pragma once

#include "game/ActorActionBody.h"
#include "game/PlayerInput.h"

namespace snow
{

struct PlayerSeed;

/**
 * @brief The actor that is played: Nier at any age, or Kaine. Class name from RTTI (vtable 0x140C92E68, 507 functions). Built so far: it
 * stands, walks, runs, dashes, jumps and falls, by the stick and one button.
 */
class ActorPlayable final : public ActorActionBody
{
public:
    /** @brief 0x1406AE9C0 (read in parts). */
    ActorPlayable(void);

    /** @brief 499: what the seed says beside the model. 0x1406CC840 (read in parts). */
    void SetSeed(const PlayerSeed& Seed);

    /** @brief 501: the devices as this frame sees them. 0x1406C9750 and 0x1406BCB40 (read), but for what scripts and menus hold back. */
    void SetInput(const PlayerInput& Input) noexcept { m_Input = Input; }

    void PrepareExecute(float Seconds) override;

    bool IsJumpPressed(void) const noexcept override { return m_Input.m_bJumpPressed; }
    uint8_t GetPlayerNumber(void) const noexcept override { return m_PlayerNumber; }

    // 391 to 399, for hands that carry nothing: 0x1406BA1A0, 0x1406BA780, 0x1406B9F80, 0x1406B9320, 0x1406BA3A0, 0x1406B99C0, 0x1406B9500,
    // 0x1406B9710 and 0x1406B9CB0 (read).
    std::string GetStandAction(void) const override;
    std::string GetWalkAction(int32_t Side, bool Begins) const override;
    std::string GetRunAction(int32_t Side, bool Begins) const override;
    std::string GetDashAction(int32_t Side, bool Begins) const override;
    std::string GetBrakeAction(int32_t Side) const override;
    std::string GetJumpAction(MoveKind From, bool Begins) const override;
    std::string GetSecondJumpAction(MoveKind From) const override;
    std::string GetFallAction(MoveKind From) const override;
    std::string GetLandAction(MoveKind From, int32_t Side, bool GoesOn) const override;

private:
    /** @brief How the names of actions begin: of those that dash, and of those in the air. */
    std::string GetDash(void) const;
    std::string GetStart(MoveKind From) const;

    PlayerInput m_Input;        // +0x15CE8 and on
    uint8_t m_PlayerNumber = 0; // PlayerSeed::m_Number
};

} // namespace snow
