#pragma once

#include "libtp/math/KMath.h"

class CActor;
class CActorModelBase;
struct DamageInfo;
struct DamageResult;

namespace snow
{

/** @brief What is seen and heard, and how the camera shakes, where a blow of the player's has met. The name is ours. */
class HitEffects
{
public:
    /**
     * @brief 0x1406A6D60 with 0x1406A3E50 and 0x1406A43F0 (read), but for the pad and for the other sounds that companions have. Only for a
     * hit that cost life.
     * @param Attacker what has struck: the player, or one of the hands of the book
     */
    static void Show(CActorModelBase& Attacker, const CActor& Target, const DamageResult& Result, const DamageInfo& Hit);

    /** @brief Where on the ball that was hit: on its skin towards the middle of the hit. In 0x1406A6D60 (read). */
    static tp::K_MATH::CVector FindPoint(const tp::K_MATH::CVector& Center, float Radius, const DamageInfo& Hit,
                                         const tp::K_MATH::CVector& Push) noexcept;
};

} // namespace snow
