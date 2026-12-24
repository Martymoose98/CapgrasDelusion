#pragma once

#include <string>
#include <string_view>

#include "game/CActor.h"

/**
 * @brief A ball in the air that can be struck: nobody sees it, and a function of the script hears of each hit. Class name from RTTI (vtable
 * 0x140B0E288, ten functions of its own); class 165, which scripts put with `_PutActorDamageDummy`.
 */
class CActorDamageDummy final : public CActor
{
public:
    /** @brief 162: 0x14010E190 (read). */
    CActorDamageDummy(void);

    /** @brief 68 and 157: +0x14F0. */
    bool IsAlive(void) const noexcept override { return m_bIsThere; }

    /** @brief How large the ball is, and who hears of it. In 0x1406EFC90 with 0x14010E630 (read). */
    void SetUp(float Radius, std::string_view Function);

protected:
    /**
     * @brief 171: 0x14010E2C0 (read): the function gets its number in the script, how strong the hit was, and whether it was magic. Not
     * built: another actor that hears of it, too (message 0x21), as no script asks for that.
     */
    bool TakeHit(DamageInfo& Hit, DamageResult& Result, int32_t Ball) override;

private:
    std::string m_Function; // +0x14F1
    bool m_bIsThere = true;
};
