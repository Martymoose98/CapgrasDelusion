#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "libtp/effect_lib/CEffect.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/math/KMath.h"

class CActorModelBase;

namespace snow
{

/**
 * @brief Where an effect of an actor is, and how it is turned: a part of the commands that start one. Read in 0x140619A00, where nobody
 * gives the fields a name; these are ours.
 */
struct EffectPlace
{
    /** @brief What the place or the turn is taken from. */
    enum class Base : uint8_t
    {
        Actor = 0,
        Waist = 1,
        NamedBone = 2,
        Part = 3, // by number; no action of the players asks for it
    };

    float m_Offset[3];             // along the axes of the base
    float m_OffsetBySize[3];       // +0x0C, for a player: times the size that its weapon gives to effects
    tp::fnd::RelPtr<char> m_Bone;  // +0x18
    int32_t m_Part;                // +0x1C
    uint8_t m_bStays;              // +0x20, where it began; or it follows the base
    Base m_Base;                   // +0x21
    uint8_t m_Unused22[2];         //
    float m_FloorAbove;            // +0x24, metres over the place from which the floor is looked for,
    float m_FloorDepth;            // +0x28, and how far down from there
    uint8_t m_bOnFloor;            // +0x2C
    uint8_t m_bOnWater;            // +0x2D, on its surface where the floor is under water
    uint8_t m_bLeavesFloor;        // +0x2E, or it keeps the height of the last floor
    uint8_t m_Unused2F;            //
    float m_Angles[3];             // +0x30, degrees about x, y and z
    uint8_t m_bDropsPitch;         // +0x3C, these three take a part of the base's turn away
    uint8_t m_bDropsYaw;           // +0x3D
    uint8_t m_bDropsRoll;          // +0x3E
    uint8_t m_Unused3F;            //
    tp::fnd::RelPtr<char> m_TurnBone; // +0x40
    int32_t m_Unknown44;           // the number of a part would be here, but retail takes the one at +0x1C
    uint8_t m_bKeepsTurn;          // +0x48, that of its beginning
    Base m_TurnBase;               // +0x49
    uint8_t m_Unused4A[2];         //
    float m_TurnFloorAbove;        // +0x4C
    float m_TurnFloorDepth;        // +0x50
    uint8_t m_bTurnsToFloor;       // +0x54, it stands upright on a slope
    uint8_t m_Unused55[3];         //
};

static_assert(offsetof(EffectPlace, m_Angles) == 0x30 && offsetof(EffectPlace, m_bKeepsTurn) == 0x48 && sizeof(EffectPlace) == 88);

/** @brief Which effect, and what it looks like. Read in 0x1401532D0 and 0x140151E10; the names of the fields are ours. */
struct EffectLook
{
    uint32_t m_Unknown00;          // 0
    tp::fnd::RelPtr<char> m_Name;  // +0x04, "efP_jumpSmoke01"; empty for none
    float m_Color[4];              // +0x08, as the eye sees it, and the opacity
    float m_Speed;                 // +0x18
    float m_SpeedByBlow;           // +0x1C, how much the speed of the actor's blows counts, if m_bByBlow is set
    float m_Size[3];               // +0x20
    float m_SizeByWeapon[3];       // +0x2C, times what the weapon says, if m_bByWeapon is set
    float m_Unknown38;             // above 0 something of the actor begins anew (+0x13158)
    uint8_t m_bByBlow;             // +0x3C
    uint8_t m_bNotByModel;         // +0x3D, or a large model has large effects
    uint8_t m_bByWeapon;           // +0x3E
    uint8_t m_bKeepsSize[3];       // +0x3F, the axes for which the weapon does not count
    uint8_t m_Unknown42;           // 2
    uint8_t m_bNotOnClass31;       // +0x43, blood of a finishing blow: not if it strikes an actor of the class number 31
    uint32_t m_Unknown44;          // 0
};

static_assert(offsetof(EffectLook, m_bByBlow) == 0x3C && sizeof(EffectLook) == 72);

/** @brief Both in one: what a table has of an effect of an actor. */
struct EffectOfActor
{
    EffectLook m_Look;
    EffectPlace m_Place;
};

static_assert(sizeof(EffectOfActor) == 160);

/** @brief The turn of what stands on a slope and looks ahead as far as the slope allows. 0x1406DBAA0 (read). */
tp::K_MATH::CMatrix StandOn(const tp::K_MATH::CVector& Normal, const tp::K_MATH::CVector& Forward) noexcept;

/**
 * @brief The effects that an actor has started, and what they follow. In retail two parts of the actor without a class name of their own:
 * the list at +0x288 and the places at +0xC820; the name is ours. The records have to stay as long as the actor.
 */
class ActorEffects
{
public:
    explicit ActorEffects(const CActorModelBase& Actor) noexcept : m_Actor(Actor) {}
    ~ActorEffects(void) { StopAll(); }

    ActorEffects(const ActorEffects&) = delete;
    ActorEffects& operator=(const ActorEffects&) = delete;

    /** @brief 132: 0x1401532D0 (read). @return names nothing if there is no such effect. */
    tp::effect_lib::CEffectHandle Start(const EffectLook& Look, const EffectPlace& Place);

    /** @brief 133: 0x1400EA8C0 (read). */
    tp::effect_lib::CEffectHandle Start(const EffectOfActor& Which) { return Start(Which.m_Look, Which.m_Place); }

    /** @brief 130: 0x140153660 (read), in the world: it stays there, and neither the weapon nor the model makes it larger. */
    tp::effect_lib::CEffectHandle StartAt(const EffectLook& Look, const tp::K_MATH::CMatrix& Place);

    /** @brief 147: takes the effects along, when the model is where it will be drawn. 0x14061A7B0 and 0x14015B120 (read). */
    void Update(void);

    /** @brief They bear nothing more and fade where they are. 0x1400E28E0 (read) for each. */
    void StopAll(void) noexcept;

    /** @brief Where an effect would be that starts now. 0x140619430 (read). */
    tp::K_MATH::CMatrix FindPlace(const EffectPlace& Place) const;

private:
    /** @brief What 0x140619A00 works on. */
    struct Follower
    {
        const EffectPlace* m_pPlace = nullptr;           // +0x10, null for one that stays where it is
        bool m_bIsPlaced = false;                        // +0x18
        tp::K_MATH::CMatrix m_Matrix;                    // +0x1C
        tp::K_MATH::CVector m_MoreOffset;                // +0x5C
        std::optional<tp::K_MATH::CVector> m_LastFloor;  // +0x68
        tp::effect_lib::CEffectHandle m_Effect;
    };

    /** @brief Creates an effect with the speed and the color of the look. */
    static tp::effect_lib::CEffect* Create(const EffectLook& Look, const tp::K_MATH::CMatrix& Place);

    Follower Follow(const EffectPlace& Place) const;
    void Move(Follower& Which) const;
    tp::K_MATH::CMatrix GetBase(EffectPlace::Base Base, const char* Bone) const noexcept;

    const CActorModelBase& m_Actor;
    std::vector<Follower> m_Followers;
};

} // namespace snow
