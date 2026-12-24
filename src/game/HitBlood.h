#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "game/FightCommands.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/math/KMath.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/xon/Bxon.h"

class CActor;
class CActorModelBase;
class CActorBodyBase;
class CActorVehicle;
struct DamageInfo;
struct DamageResult;

namespace snow
{

/** @brief How an enemy bleeds, a row of snow_enemy_blood_offset.bxon by the name of its model. Read in 0x1401920A0; the names are ours. */
struct EnemyBloodSetting
{
    struct Offset
    {
        float m_Out; // metres from the waist, to where the blow came from
        float m_Up;
    };

    /** @brief The least and the most. */
    struct Range
    {
        float m_Least;
        float m_Most;
    };

    struct Set
    {
        int32_t m_OffsetCount;
        tp::fnd::RelPtr<Offset> m_Offsets; // the first for who stands, the second for who lies
        Range m_StainSize;
        Range m_SpraySize;   // +0x10, of the effect
        Range m_StainRadius; // +0x18, metres from the waist
        int32_t m_StainCount[2]; // +0x20
    };

    static_assert(sizeof(Set) == 40);

    /** @brief The sets that are used here. The second one belongs to finishing blows. */
    static constexpr size_t kUsual = 0;
    static constexpr size_t kWide = 3;
    static constexpr size_t kDeadly = 4;
    static constexpr size_t kSets = 5;

    tp::xon::hash_utf8_ptr m_Model;
    uint32_t m_Unknown08[2];
    Set m_Sets[kSets];
};

static_assert(offsetof(EnemyBloodSetting, m_Sets) == 0x10 && sizeof(EnemyBloodSetting) == 216);

/** @brief The payload of snow_enemy_blood_offset.bxon. The type's name and number are the file's. */
struct EnemyBloodSettingPackage
{
    static constexpr uint32_t kTypeId = 0xF5BED203;

    int32_t m_Count;
    tp::fnd::RelPtr<EnemyBloodSetting> m_Settings;
    float m_SpraySpeed; // how fast the effects of the sprays play
};

/** @brief The payload of actor_decal_setting.bxon: which decals actors leave. The type's name and number are the file's. */
struct ActorDecalSettingPackage
{
    static constexpr uint32_t kTypeId = 0x8E7BEE2E;

    struct Kinds
    {
        int32_t m_Count;
        tp::fnd::RelPtr<int32_t> m_Kinds;
    };

    Kinds m_Ground;   // of a hit, one of them by chance: 0x140196C30
    Kinds m_Others[5]; // of finishing blows and more
};

/** @brief How the blows of one action stain the ground, while it lasts: command::ReserveGroundBloodParam::Work by its type information. */
class GroundBloodWish
{
public:
    /** @brief 0x14067E2C0 (read). */
    void Set(const command::ReserveGroundBlood& Command) noexcept
    {
        m_pCommand = &Command;
        m_Count = Command.m_bBeginsAnew != 0 || Command.m_Limit < 0 ? 0 : m_Count;
    }

    void End(void) noexcept { *this = {}; }

    const command::ReserveGroundBlood* GetCommand(void) const noexcept { return m_pCommand; }

    /** @brief Whether one more is allowed. 0x14019DBC0 (read). */
    bool HasLeft(void) const noexcept { return m_pCommand == nullptr || m_pCommand->m_Limit < 0 || m_Count < m_pCommand->m_Limit; }
    void CountOne(void) noexcept { ++m_Count; }

private:
    const command::ReserveGroundBlood* m_pCommand = nullptr; // +0x48; the action's file stays
    int32_t m_Count = 0;                                     // +0x70
};

/**
 * @brief The blood of a hit: what spurts out, and the stains that it leaves on the ground. In retail these are functions of the actors; the
 * class is ours. Not built: the blood of finishing blows (0x140191330, 0x140194770, 0x1406B7DE0) and of enemies with classes of their own.
 */
class HitBlood
{
public:
    static HitBlood& GetInstance(void);

    /** @brief Asks for the two tables, which stay. */
    void LoadFiles(void);

    /** @brief 387: an enemy was hurt. 0x1401920A0 (read), but for a kind of maps where nobody bleeds (0x14435AF44), and for bosses. */
    void OnEnemyHurt(const CActorBodyBase& Who, const DamageResult& Result);

    /**
     * @brief Stains round the feet of the player. 0x1406B7820 (read).
     * @param Kinds two kinds of decals, by chance
     * @param StepSeconds each comes so much later than the one before
     */
    void StainRoundFeet(const CActor& Who, const int32_t (&Kinds)[2], int32_t Count, float StepSeconds);

    /** @brief How many stains a hit of the player's makes: the end of 0x1406C7B90 (read). */
    static int32_t DrawStainCount(const DamageInfo& Hit) noexcept;

    /** @brief Whether whoever is hit bleeds from it. 0x140186410 (read), but for one kind of blow of a companion's. */
    static bool Bleeds(const DamageInfo& Hit) noexcept;

    /**
     * @brief To which side of the line to the attacker a stain goes: the one to which the blade has swung. In 0x1401920A0 (read).
     * @param Swing radians, the third angle of DamageHitSpec::m_SoftEffect
     * @return radians
     */
    static float DrawStainAngle(float Swing) noexcept;

    /** @brief One of the sets for a model, or null. 0x140185130 (read). */
    const EnemyBloodSetting::Set* FindSet(const CActorModelBase& Who, size_t Set) const;

    /**
     * @brief A stain that a program of an animal or boss asks for: native function 293, in 0x14011E229 (read).
     * @param Which of the lists of the table, by the programs' numbers: 0 to 4
     */
    void StainFor(const CActorModelBase& Who, int32_t Which, const tp::K_MATH::CMatrix& Place, float Delay) const;

    /** @brief The angles in which the blood of a hit spurts, as its action gives them; nothing without one. 0x140185490 (read). */
    static tp::K_MATH::CVector DrawSprayAngles(const DamageInfo& Hit) noexcept;

    /** @brief The effects whose time has not come yet. */
    void Update(float Seconds);

    void Clear(void) noexcept { m_Later.clear(); }
    void Finalize(void) noexcept;

private:
    struct LaterEffect
    {
        tp::K_MATH::CMatrix m_Place;
        float m_Size;
        float m_SecondsLeft;
    };

    template <typename T>
    static const T* GetTable(const tp::fnd::SharedHandle<tp::res::ResourcePack>& Pack, const char* FileName);

    const EnemyBloodSetting* FindSetting(const CActorModelBase& Who) const;
    const EnemyBloodSetting* FindSetting(std::string Name) const;

    /** @brief One of the kinds for the ground, or -1. */
    int32_t DrawGroundKind(void) const;

    void StainGround(const CActorBodyBase& Who, const DamageResult& Result, const EnemyBloodSetting::Set& Usual) const;

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Settings; // param/enemy/snow_enemy_blood_offset
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Decals;   // param/xon/actor_decal_setting
    std::vector<LaterEffect> m_Later;
};

} // namespace snow
