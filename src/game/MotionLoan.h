#pragma once

#include <cstdint>
#include <vector>

#include "libtp/mot/Cjf.h"
#include "libtp/mot/Cmf.h"

/** @brief Somebody who plays a motion: their skeleton, and how they stand. Ours. */
struct MotionSide
{
    const tp::mot::Cjf& m_Skeleton;
    const tp::mot::Cmf& m_Stay;
};

/**
 * @brief A motion of one model for another whose bones have the same names: what each bone does, seen from how the lender stands, is done from
 * how the borrower stands. Bones that only one of them has, or that point elsewhere, stay as they are. Ours: retail has nothing like it.
 * @return a KPK with that one motion, which has to stay as long as it is played; empty if the motion or a skeleton is none
 */
std::vector<uint8_t> LendMotion(const tp::mot::Cmf& Motion, const MotionSide& Lender, const MotionSide& Borrower, const char* Name);
