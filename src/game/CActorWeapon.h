#pragma once

#include "game/CActorModelBase.h"

/**
 * @brief A weapon that the player has: a model of its own that is placed anew in every frame. Class name from RTTI (vtable 0x140B8E4C8).
 * Whom it hits is not built.
 */
class CActorWeapon final : public CActorModelBase
{
public:
    CActorWeapon(void) = default;

    /** @brief 241: always. */
    bool HasRimLight(void) const noexcept override { return true; }

    /** @brief 158: 0x1403C0390 (read). The place is only known now, so the motion of an old model goes on here. */
    void UpdateModel(float Seconds) override;

    /** @brief 261: 0x1403C02E0 (read). The straps of a weapon do not lie down on the floor that the weapon's own height stands for. */
    void OnModelSet(void) noexcept;
};
