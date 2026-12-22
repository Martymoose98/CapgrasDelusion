#pragma once

#include <map>

#include "game/CActorHumanNpc.h"

/**
 * @brief What people say because the player speaks to them or comes by. In retail each of them does this alone, in a state of their own
 * (CStateEventTalk_Human, 0x1402FE170 and 0x1402FE7A0); here one looks after all.
 */
class PeopleTalks
{
public:
    static PeopleTalks& GetInstance(void);

    /** @brief One frame, unless something else is said or the game stands still. */
    void Update(void);

    /** @brief Before the people of a map go. */
    void Clear(void) noexcept { m_Seen.clear(); }

private:
    void SayInPassing(CActorHumanNpc& Person, const tp::K_MATH::CVector& Player);

    std::map<const CActor*, bool> m_Seen; // whether the player has been in their view since coming near; +0x16918 of the person
};
