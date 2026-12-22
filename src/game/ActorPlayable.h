#pragma once

#include <array>
#include <optional>
#include <string>

#include "game/ActorActionBody.h"
#include "game/LerpParameter.h"
#include "game/PlayerNeckController.h"
#include "game/PlayerInput.h"

namespace snow
{

struct DamageSpec;
struct PlayerSeed;

/**
 * @brief The actor that is played: Nier at any age, or Kaine. Class name from RTTI (vtable 0x140C92E68, 507 functions). Built so far: it
 * stands, walks, runs, dashes, jumps and falls, by the stick and one button, carries a weapon and looks about. Not built: feet that find
 * the ground.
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

    /** @brief 370: how it takes hits. 0x140673FF0 (read). The row has to stay. */
    void SetDamageSpec(const DamageSpec& Spec) noexcept { m_pDamageSpec = &Spec; }

    /** @brief 70: enemies and what can be broken, and one more that is not known. 0x1400F88D0 (read). */
    uint32_t GetTargets(void) const noexcept override { return Kind_Unknown001 | Kind_Enemy | Kind_Unknown800; }

    /** @brief 82 to 84: a ball at each of some bones, out of a table that is not built: 0x1406BBAE0. So it is one round the waist. */
    float GetHitBallRadius(int32_t /*Ball*/) const noexcept override { return GetRadius(); }

    /** @brief The places on it for weapons and more: those of its clothes, which go first, and the others. Part of 0x1406CCE20 (read). */
    void SetParts(const PlayerParts* pOfClothes, const PlayerParts* pCommon) noexcept;

    /** @brief One of the places in the world; its own for one that there is not. 194: 0x1406BB070 (read). */
    tp::K_MATH::CMatrix GetPartPlace(int32_t Number) const noexcept override;

    /** @brief Where its weapon is now, in the hand or on the back. 0x1406BBF20 (read). */
    tp::K_MATH::CMatrix GetWeaponPlace(void) const noexcept;

    /** @brief Takes the weapon in the hand or puts it away. +0x6BA51. */
    void SetWeaponInHand(bool Value) noexcept override { m_bHasWeaponInHand = Value; }
    bool HasWeaponInHand(void) const noexcept { return m_bHasWeaponInHand; }

    /** @brief 0x14067AE90 (read). */
    void SetWeaponBones(const char* InHand, const char* Away) override;

    /** @brief From where it is now the weapon goes to its other place within some seconds. 0x1406CDDD0 (read). */
    void MoveWeapon(float Seconds) noexcept override;

    /** @brief Whether the weapon is seen at all, and whether it may be drawn and put away by itself. +0x6BA52 and +0x6BBF2. */
    void SetWeaponShown(bool Value) noexcept { m_bShowsWeapon = Value; }
    bool IsWeaponShown(void) const noexcept { return m_bShowsWeapon; }
    void SetMayDraw(bool Value) noexcept { m_bMayDraw = Value; }
    bool MayDraw(void) const noexcept override { return m_bMayDraw; }

    /** @brief Whether the player is at ease, as in a village: a script says so. +0x6B761. */
    void SetRelaxed(bool Value) noexcept { m_bIsRelaxed = Value; }
    bool IsRelaxed(void) const noexcept { return m_bIsRelaxed; }

    /** @brief From where the map is seen, and what the player may do there: a script says so. +0x6B775. Only the book asks for it yet. */
    void SetShootingMode(uint8_t Value) noexcept { m_ShootingMode = Value; }
    uint8_t GetShootingMode(void) const noexcept { return m_ShootingMode; }

    /** @brief 492: the strap at its back and its numbers go by the weapon now. 0x1406C2AC0 and 0x140623FB0 (read). */
    void OnWeaponChange(void);

    player_neck_controller* GetNeck(void) noexcept override { return &m_Neck; }

    /** @brief Whether the head stays straight, for a script. +0x6BA58. */
    void SetProhibitsNeck(bool Value) noexcept { m_bProhibitsNeck = Value; }

    uint8_t GetWeaponInHand(void) const noexcept override;
    uint8_t GetWeaponKind(void) const noexcept override;

    /** @brief 320: what the action before has asked of the book goes back, too. */
    void OnActionStart(const char* Name) noexcept override;

    void PrepareExecute(float Seconds) override;

    /** @brief 159: 0x1406C6F20 (read in parts). */
    void LastUpdate(float Seconds) override;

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

protected:
    /** @brief 171: 0x1406C7B90 (read in parts): the numbers, and the time without hits. */
    bool TakeHit(DamageInfo& Hit, DamageResult& Result, int32_t Ball) override;
    void OnDeath(void) override;

    /** @brief 156: 0x1406C96D0 (read in parts). */
    bool ExecuteSecond(float Seconds) override;

    /** @brief 255: 0x1406C0120 (read), but for the body that turns to where it goes, and the feet. */
    void AdjustPose(float Seconds) override;

private:
    const PlayerPart* FindPart(int32_t Number) const noexcept;

    tp::K_MATH::CMatrix GetWeaponBase(void) const noexcept;

    /** @brief The head with the axes of an actor. 280: 0x1401552B0 (read). */
    tp::K_MATH::CMatrix GetHeadPlace(void) const noexcept;

    /** @brief How the names of actions begin: of those that dash, and of those in the air. */
    std::string GetDash(void) const;
    std::string GetStart(MoveKind From) const;

    PlayerInput m_Input;                                                // +0x15CE8 and on
    uint8_t m_PlayerNumber = 0;                                         // PlayerSeed::m_Number
    const PlayerParts* m_pPartsOfClothes = nullptr;                     // +0x64020
    const PlayerParts* m_pParts = nullptr;                              // +0x64018
    bool m_bHasWeaponInHand = false;                                    // +0x6BA51
    std::optional<std::array<std::string, 2>> m_WeaponBones;            // of the work of a ChangeWeaponAttach: in the hand, and away
    bool m_bShowsWeapon = true;                                         // +0x6BA52
    bool m_bMayDraw = true;                                             // +0x6BBF2, the other way round
    bool m_bProhibitsNeck = false;                                      // +0x6BA58
    bool m_bIsRelaxed = false;                                          // +0x6B761
    uint8_t m_ShootingMode = 0;                                         // +0x6B775
    int32_t m_HeadBone = tp::mot::Cjf::kNoBone;                         // +0x62C48
    tp::K_MATH::CMatrix m_WeaponFrom;                                   // +0x6BA70
    lerp_parameter<float> m_WeaponWay = { 0.0f, 0.1f, 0.001f, 0.001f }; // +0x6BAB0, set up in 0x1406CB170
    player_neck_controller m_Neck;                                      // +0x6C5D8
    const DamageSpec* m_pDamageSpec = nullptr;                          // +0x62D80
};

} // namespace snow
