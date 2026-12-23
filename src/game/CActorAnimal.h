#pragma once

#include "game/CActorHasScript.h"

/**
 * @brief Cats, dogs, pigs and the like: nothing but a program and their motions. Class name from RTTI (its functions at 0x140AEC998).
 */
class CActorAnimal final : public CActorHasScript
{
public:
    /** @brief 0x1401459C0 (read). */
    CActorAnimal(void);

protected:
    /** @brief 55: 0x14003EA60 (read): always. */
    bool IsLeftWithItems(void) const noexcept override { return true; }
};

/**
 * @brief Sheep. Class name from RTTI (its functions at 0x140AED740). Not built: what the name says, a second object that plays what goes
 * with its motions (+0x179E0). What it leaves lies on the ground: slot 55 answers +0x179D8, which nothing sets (read).
 */
class CActorAnimalHasTwoSequencer final : public CActorHasScript
{
public:
    /** @brief 0x140147050 (read). */
    CActorAnimalHasTwoSequencer(void);
};
