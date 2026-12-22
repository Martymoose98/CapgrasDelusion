#pragma once

#include "game/CActorHasScript.h"

/** @brief Cats, dogs, pigs and the like: nothing but a program and their motions. Class name from RTTI (its functions at 0x140AEC998). */
class CActorAnimal final : public CActorHasScript
{
public:
    /** @brief 0x1401459C0 (read). */
    CActorAnimal(void);

protected:
    std::string_view GetMotionName(int32_t Number) const noexcept override;
};
