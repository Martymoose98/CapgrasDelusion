#pragma once

#include "game/ActorActionBody.h"
#include "game/LerpParameter.h"
#include "game/PlayerNeckController.h"
#include "game/PlayerInput.h"

namespace snow
{

struct DamageSpec;
struct HitRates;
struct PlayerCommonSpec;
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
    void SetInput(const PlayerInput& Input, float Seconds) noexcept;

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

    /** @brief From where it is now the weapon goes to its other place within some seconds. 0x1406CDDD0 (read). */
    void MoveWeapon(float Seconds) noexcept override;

    /** @brief Whether the weapon is seen at all, and whether it may be drawn and put away by itself. +0x6BA52 and +0x6BBF2. */
    void SetWeaponShown(bool Value) noexcept { m_bShowsWeapon = Value; }
    bool IsWeaponShown(void) const noexcept { return m_bShowsWeapon; }
    void SetMayDraw(bool Value) noexcept { m_bMayDraw = Value; }
    bool MayDraw(void) const noexcept override { return m_bMayDraw; }

    /** @brief 492: the strap at its back and its numbers go by the weapon now. 0x1406C2AC0 and 0x140623FB0 (read). */
    void OnWeaponChange(void);

    player_neck_controller* GetNeck(void) noexcept override { return &m_Neck; }

    /** @brief Whether the head stays straight, for a script. +0x6BA58. */
    void SetProhibitsNeck(bool Value) noexcept { m_bProhibitsNeck = Value; }

    uint8_t GetWeaponInHand(void) const noexcept override;
    uint8_t GetWeaponKind(void) const noexcept override;

    /** @brief 357 to 360: 0x1406B4A20, 0x14066F630, 0x140670BD0 and 0x14066F640 (read). */
    AttackStrength GetAttackStrength(void) const override;
    float GetWeaponLength(void) const noexcept override;
    size_t GetSwingLevel(void) const noexcept override;

    /** @brief 173: 0x1406C3650 (read in parts): the moment for which everything stands still. */
    void OnOwnHit(CActor& Target, const DamageResult& Result, const DamageInfo& Hit) override;

    /** @brief What is the same for all players; null for none. The file has to stay. */
    void SetCommonSpec(const PlayerCommonSpec* pSpec) noexcept { m_pCommon = pSpec; }
    const PlayerCommonSpec* GetCommonSpec(void) const noexcept { return m_pCommon; }

    /** @brief What its weapon, or magic of those who go along, changes about a hit; null for nothing. In 0x1400E34B0 (read). */
    const HitRates* GetHitRates(const CActor& Target, const DamageInfo& Hit) const noexcept;

    void KeepWishes(bool Value) noexcept override { m_bKeepsWishes = Value; }
    void ForgetWishes(void) noexcept override { m_KeptButtons = {}; }

    /** @brief At the start of the story there are only quick blows, on both buttons. +0x6B774, _SetPlayerLimitMode. */
    void SetLimited(bool Value) noexcept { m_bIsLimited = Value; }

    /** @brief 467 and 468: whether it can do something now, if the action lets it in. 0x1406B67F0 (read), but for magic. */
    bool CanDo(Wish Which, bool Always = false) const noexcept;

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
    /** @brief 448: 0x1406CDEC0 (read), but for magic, the finisher and changing the weapon. */
    void DecideWishes(void) override;

    /** @brief 171: 0x1406C7B90 (read in parts): the numbers, and the time without hits. */
    bool TakeHit(DamageInfo& Hit, DamageResult& Result, int32_t Ball) override;
    void OnDeath(void) override;

    /** @brief 156: 0x1406C96D0 (read in parts). */
    bool ExecuteSecond(float Seconds) override;

    /** @brief 255: 0x1406C0120 (read), but for the body that turns to where it goes, and the feet. */
    void AdjustPose(float Seconds) override;

private:
    /** @brief A button as it is asked for: down, gone down in this frame, down for a while now, let go. */
    struct ButtonState
    {
        bool m_bHeld = false;
        bool m_bPressed = false;
        bool m_bLong = false; // in the one frame in which it becomes that
        bool m_bReleased = false;
        float m_Frames = 0.0f;
    };

    using ButtonStates = std::array<ButtonState, static_cast<size_t>(FightButton::Count)>;

    /** @brief What a button stands for: 0x1406BA9C0 (read). */
    Wish GetWishOf(FightButton Button) const noexcept;

    /** @brief All buttons that stand for a wish, as one. 502: 0x1406BA9C0 (read). @param Always not what was kept, but this frame */
    ButtonState GetButton(Wish Which, bool Always = false) const noexcept;

    /** @brief Whether the action lets it in now: 496 and 497 with the masks of ActionCancel. */
    bool IsAskedFor(Wish Which) const noexcept;

    bool DecideBlow(Wish Which);
    void DecideMoving(void);

    const PlayerPart* FindPart(int32_t Number) const noexcept;

    /** @brief The head with the axes of an actor. 280: 0x1401552B0 (read). */
    tp::K_MATH::CMatrix GetHeadPlace(void) const noexcept;

    /** @brief How the names of actions begin: of those that dash, and of those in the air. */
    std::string GetDash(void) const;
    std::string GetStart(MoveKind From) const;

    PlayerInput m_Input;                                                // +0x15CE8 and on
    ButtonStates m_Buttons;                                             // +0x15CD8
    ButtonStates m_KeptButtons;                                         // +0x15E48
    bool m_bKeepsWishes = false;                                        // +0x15FB8
    bool m_bIsLimited = false;                                          // +0x6B774
    const PlayerCommonSpec* m_pCommon = nullptr;                        // +0x64008
    uint8_t m_PlayerNumber = 0;                                         // PlayerSeed::m_Number
    const PlayerParts* m_pPartsOfClothes = nullptr;                     // +0x64020
    const PlayerParts* m_pParts = nullptr;                              // +0x64018
    bool m_bHasWeaponInHand = false;                                    // +0x6BA51
    bool m_bShowsWeapon = true;                                         // +0x6BA52
    bool m_bMayDraw = true;                                             // +0x6BBF2, the other way round
    bool m_bProhibitsNeck = false;                                      // +0x6BA58
    int32_t m_HeadBone = tp::mot::Cjf::kNoBone;                         // +0x62C48
    tp::K_MATH::CMatrix m_WeaponFrom;                                   // +0x6BA70
    lerp_parameter<float> m_WeaponWay = { 0.0f, 0.1f, 0.001f, 0.001f }; // +0x6BAB0, set up in 0x1406CB170
    player_neck_controller m_Neck;                                      // +0x6C5D8
    const DamageSpec* m_pDamageSpec = nullptr;                          // +0x62D80
};

} // namespace snow
