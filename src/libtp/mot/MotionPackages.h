#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "libtp/mot/Cmf.h"
#include "libtp/res/Kpk.h"

namespace tp::mot
{

/**
 * @brief The packages a model takes its motions from, as one row of numbers: those of the second go on where the first ends. Retail keeps
 * four slots inside CMotionManagerBase, at +0xE8; the name is ours. The bytes belong to the resources.
 */
class MotionPackages
{
public:
    static constexpr int32_t kNoMotion = -1;
    static constexpr int32_t kMaxPackages = 4;

    /** @brief False for a damaged package or a fifth one. 0x140842E00 (read). */
    bool Add(const res::Kpk& Package);
    void Clear(void) noexcept { m_Packages.clear(); }

    /** @brief Only the first few stay. Ours: retail empties the place of each. */
    void KeepFirst(int32_t Packages) noexcept;
    int32_t GetPackageCount(void) const noexcept { return static_cast<int32_t>(m_Packages.size()); }

    /** @brief 0x1408434A0 (read). */
    int32_t GetCount(void) const noexcept;

    /** @brief A motion, or an invalid one for a number that is not there. 0x1408432A0 (read). */
    Cmf Get(int32_t Index) const noexcept { return Cmf(GetBytes(Index)); }

    /** @brief The name of a motion, or nothing for a number that is not there. 0x1408465B0 (read at its callers). */
    std::string GetName(int32_t Index) const;

    /** @brief A motion's number by its name, whatever the case of its letters, or kNoMotion. 0x140846520 (read). */
    int32_t Find(const char* Name) const noexcept;

private:
    std::span<const uint8_t> GetBytes(int32_t Index) const noexcept;

    std::vector<res::Kpk> m_Packages;
};

} // namespace tp::mot
