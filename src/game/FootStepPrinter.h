#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "libtp/effect_lib/CParticleStatus.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/math/KMath.h"
#include "libtp/res/ResourcePack.h"

struct CollisionHit;

namespace snow
{

class ActorActionBody;
struct FootStepPackage;
struct FootPrint;

/**
 * @brief The prints that feet leave: in sand and snow always, and for some steps after blood. Prints are effects like others. Class name
 * and singleton from RTTI (vtable 0x140ABEBD0). Not built: blood that is painted on the ground (0x14006C360), which makes feet bloody, too.
 */
class FootStepPrinter
{
public:
    /** @brief What sticks to one foot. 12 bytes, three of them at +0x6D724 of the player. */
    struct Foot
    {
        enum class State : int32_t
        {
            Clean = 0,
            Bloody = 1,
            Wet = 2,
        };

        State m_State = State::Clean;
        int32_t m_StepsLeft = 0;
        int32_t m_Material = 0; // of the last ground
    };

    using Feet = std::array<Foot, 2>;

    static FootStepPrinter& GetInstance(void);

    /** @brief Asks for foot_step.bxon. 0x14063F8A0 (read). */
    void LoadFiles(void);

    /** @brief The map begins, or is over and its prints go at once. Part of 0x14070FDE0, and 0x14063ECC0 (read). */
    void StartMap(void) noexcept { m_bIsMapRunning = true; }
    void EndMap(void) noexcept;

    /** @brief A pool begins to grow where a certain effect starts, that of blood on the floor. 0x14063F3D0 (read). */
    void OnEffect(uint32_t Number, const tp::K_MATH::CMatrix& Place);

    /**
     * @brief A foot comes down. 0x14063F530 (read).
     * @param Forward the third axis of its bone
     * @param SetName "nier010_foot_step_default_l"
     */
    void TakeStep(ActorActionBody& Actor, Foot& Which, const tp::K_MATH::CVector& Forward, const CollisionHit& Ground, const char* SetName);

    /** @brief 0x14063ED70 (read). */
    void Update(float Seconds);

    size_t GetPoolCount(void) const noexcept { return m_Pools.size(); }

    void Finalize(void) noexcept;

private:
    static constexpr size_t kLimit = 64; // of the pools, and of the prints

    /** @brief ground_blood by its type information, 96 bytes there. */
    struct GroundBlood
    {
        tp::K_MATH::CVector m_Place; // +0x30
        float m_SecondsLeft;         // +0x44
        float m_Age;                 // +0x48
        float m_Radius;              // +0x50
    };

    /** @brief foot_stamp_object by its type information. */
    struct FootStamp
    {
        tp::effect_lib::CEffectHandle m_Effect;
        float m_SecondsLeft;
    };

    const FootStepPackage* GetPackage(void) const noexcept;

    /** @brief 0x14063E8E0 (read). */
    void Print(ActorActionBody& Actor, const FootPrint& Which, const tp::K_MATH::CVector& Forward, const CollisionHit& Ground,
               float Seconds);

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Files;
    std::vector<GroundBlood> m_Pools;  // +0x10
    std::vector<FootStamp> m_Stamps;   // +0x1850
    bool m_bIsMapRunning = false;      // +0x2088
};

} // namespace snow
