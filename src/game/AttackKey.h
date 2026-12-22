#pragma once

#include <cstdint>
#include <string>

namespace snow
{

class ActorActionBody;

/** @brief What the player's hands can ask for beside moving. Retail's numbers; the names are ours, by the actions that come of them. */
enum class Wish : int32_t
{
    None = -1,
    Dodge = 0,
    Guard = 1,
    Light = 2, // the button for quick blows
    Heavy = 3,
    Finisher = 4, // of somebody who lies on the ground
    FirstMagic = 5,
    LastMagic = 12,
    KaineSpin = 13,
    KaineDash = 14,
    Count = 15,
};

/**
 * @brief Which blow or magic it is. Each part has a word, and together they are the name of an action: "sws_spd_trg_def_g_c01" and then
 * "_begin". 32 bytes at +0x4D0 of the controller; the numbers are retail's, the names are ours, by those words (0x1412FB310 to 0x1412FB3D0).
 */
struct AttackKey
{
    enum class Place : int32_t
    {
        Ground = 0,
        Air = 1,
        None = 3,
    };

    enum class Situation : int32_t
    {
        Usual = 0,
        Dash = 1,
        Dodge = 2,
        Jump = 3,      // while the ground is hardly left, or on it before that
        AfterJump = 4, // "jdg"
        JustGuard = 5,
        InAttack = 6, // magic between blows
        Unknown7 = 7,
        None = 8,
    };

    enum class Press : int32_t
    {
        Pressed = 0,
        Held = 1,
        Charged = 2,
        Quick = 3,
        None = 4,
    };

    enum class Kind : int32_t
    {
        Light = 0,
        Heavy = 1,
        FirstMagic = 2,
        KaineSpin = 10,
        KaineDash = 11,
        None = 13,
    };

    enum class Weapon : int32_t
    {
        Sword = 0,
        LargeSword = 1,
        Spear = 2,
        None = 4,
    };

    static constexpr int32_t kNoVariant = -1;
    static constexpr int32_t kDodgeForward = 1; // of m_DodgeSide: any other is backwards
    static constexpr int32_t kNoSide = 4;

    int32_t m_Step = 0; // of a combo, from 1 on
    int32_t m_Variant = kNoVariant;
    Place m_Place = Place::None;
    Situation m_Situation = Situation::None;
    Press m_Press = Press::None;
    Kind m_Kind = Kind::None;
    Weapon m_Weapon = Weapon::None;
    int32_t m_DodgeSide = 0;

    bool operator==(const AttackKey&) const noexcept = default;

    /** @brief The weapon may be missing. */
    bool IsValid(void) const noexcept;

    /** @brief Without the "_begin"; empty for one that is not valid. 0x1405385C0 (read). */
    std::string GetName(void) const;

    /** @brief Whether the actor has the action. 0x1406ABAE0 (read). */
    bool IsKnownTo(const ActorActionBody& Actor) const;

    /**
     * @brief The blow that comes after the last one, or a simpler one that the actor knows: 0x1406ABC10 (read).
     * @return false if there is none
     */
    bool Resolve(const ActorActionBody& Actor);
};

} // namespace snow
