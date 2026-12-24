#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "game/BulletAbility.h"
#include "game/BulletAims.h"
#include "game/CBulletCtrl.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"

/** @brief All that a shot needs. Retail's 0x140312C90 takes the parts one by one. */
struct BulletShot
{
    int32_t m_Number = 0;                // the row of ShootAbility
    float m_Strength = 1.0f;             // times the numbers in the bullet's row: an attack, for one
    CActor::Handle m_Shooter;
    tp::K_MATH::CMatrix m_Place;         // from where, along its third axis
    const BulletAims* m_pAims = nullptr; // null: the row says how some are found
    uint32_t m_Kinds = 0;                // whom it can hit, of CActor::Kind; 0: the row says it
    const BulletOrder* m_pOrder = nullptr;
    float m_Delay = 0.0f;                // seconds until it begins, there where it was ordered: retail keeps such shots in 0x1402AA6A0
};

/**
 * @brief Makes the bullets of everybody and takes them through every frame. The name is that of the original's markers
 * ("BulletMan.Execute"); there is one, at 0x141164D80. The bullets are actors, but not of ActorMan's.
 */
class BulletMan
{
public:
    static constexpr size_t kMaxBullets = 704; // 0x14031DBC0

    static BulletMan& GetInstance(void);

    /** @brief The tables. They stay until the program ends. */
    void LoadFiles(void);

    /**
     * @brief Shoots: whoever strikes does it while the actors decide what to do. 0x140312C90 (read), but for a shot that is turned to an
     * enemy ahead, and the patterns that no player's magic has.
     * @return how many bullets there are now that were not
     */
    int32_t Make(const BulletShot& Shot);

    /** @brief One that somebody has made: takes it along until it has ended. In 0x14031BDA0 (read). False when there are too many. */
    bool Add(std::unique_ptr<CBulletCtrl> Bullet);

    /** @brief They fly, and put their hits into DamageMan, before it tries those of this frame. 0x140317640 (read). */
    void Execute(float Seconds);

    /** @brief All that fly end as if their time were over. 0x140318A80 (read). */
    void EndAll(void);

    /** @brief At the end of a map, and when a script wants none any more: 0x1403189A0 (read). */
    void Clear(void) noexcept { m_Bullets.clear(); }

    /** @brief Before the PACKs themselves go. Ours. */
    void Finalize(void) noexcept;

    const std::vector<std::unique_ptr<CBulletCtrl>>& GetBullets(void) const noexcept { return m_Bullets; }

    /** @brief The rows, or null. 0x140406E20, 0x140406DE0 and 0x140406DA0 (read). */
    const ShootAbility* FindShot(int32_t Number) const noexcept { return Find<ShootAbility>(kShotFile, Number); }
    const BulletAbility* FindBullet(int32_t Number) const noexcept { return Find<BulletAbility>(kBulletFile, Number); }
    const BulletLook* FindLook(int32_t Number) const noexcept { return Find<BulletLook>(kLookFile, Number); }

    /**
     * @brief How the bullets of a fan are turned to the side: the middle first, then left and right in turn; an even number has no middle.
     * 0x14031E560 (read). @return radians
     */
    static float GetFanAngle(int32_t Index, int32_t Count, float Degrees) noexcept;

    /** @brief Turned about one of its own axes, where it is. 0x1400FA930 (read). */
    static tp::K_MATH::CMatrix TurnAbout(const tp::K_MATH::CMatrix& Place, int32_t Axis, float Angle) noexcept;

private:
    static constexpr const char* kPackName = "snow/struct2bin/struct_2_bin";
    static constexpr const char* kShotFile = "ShootAbilityOrigin.binl";
    static constexpr const char* kBulletFile = "BulletAbilityOrigin.binl";
    static constexpr const char* kLookFile = "BulletAbilityEffectOrigin.binl";

    template <typename T>
    const T* Find(const char* File, int32_t Number) const noexcept;

    /** @brief Whom the bullets of a row can hit. In 0x140312C90 (read). */
    static uint32_t ChooseKinds(const ShootAbility& Row, const CActor* pShooter) noexcept;

    /** @brief 0x14031DBC0 (read). */
    std::unique_ptr<CBulletCtrl> MakeOne(const BulletShot& Shot, const ShootAbility& Row, const tp::K_MATH::CMatrix& Place, uint32_t Kinds,
                                         const BulletAims& Aims, int32_t Index) const;

    /** @brief A player's bullet that begins behind a wall has met it. In 0x140312C90 (read). */
    static void MeetWallBefore(CBulletCtrl& Bullet, const CActor& Shooter);

    std::vector<std::unique_ptr<CBulletCtrl>> m_Bullets; // +0x78
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Files;
};
