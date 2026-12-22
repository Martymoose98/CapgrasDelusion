#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "enlighten/RadDataBlock.h"
#include "enlighten/SystemDataBlock.h"

namespace Enlighten
{

/**
 * @brief Keeps the last four unpacked blocks of a system's visibility data: the sun hardly moves, so the next question nearly always goes
 * to the same ones. What retail calls the PrecomputedVisibilityWorkspace; it lies in a piece of memory there (0x14075E9B0, read).
 */
class PrecomputedVisibilityWorkspace
{
public:
    static constexpr size_t kSlotCount = 4;

    /** @param Visibility has to stay where it is, and to be whole: see FindVisibilityFault. */
    PrecomputedVisibilityWorkspace(const VisibilityHeader& Visibility, int32_t ClusterCount);

    const VisibilityHeader& GetData(void) const noexcept { return *m_Visibility; }

    /** @brief The unpacked bytes of four places. 0x14075F4F0 (read). */
    std::array<const uint8_t*, kSlotCount> Find(const std::array<int32_t, kSlotCount>& Places) noexcept;

private:
    static constexpr int32_t kEmpty = -1;

    std::span<uint8_t> GetSlot(size_t Slot) noexcept { return std::span<uint8_t>(m_Bytes).subspan(Slot * m_BlockSize, m_BlockSize); }

    const VisibilityHeader* m_Visibility;
    size_t m_PlaceSize;
    size_t m_BlockSize;
    std::array<int32_t, kSlotCount> m_BlockInSlot;
    std::vector<uint8_t> m_Bytes;
};

/**
 * @brief How much of each cluster the sun reaches, 0 to 255, for DoDirectInputLighting. It is mixed from the four stored places next to
 * the sun. 0x1407395F0 with 0x140760B20, 0x140760040 and 0x140760190 (read); the name is retail's (an error text).
 *
 * Only the sun has shadows in the game's global illumination. Retail could also be given the shadows of the other lamps, a bit for each
 * sample; nothing in the game does that (0x140780E10 is never called, read), so those lamps shine through walls.
 * @param Direction the way the light goes; three floats.
 * @param Visibility a byte for each cluster.
 */
bool SetDirectionalVisibility(const InputWorkspace& Workspace, PrecomputedVisibilityWorkspace& Precomputed, const float (&Direction)[4],
                              std::span<uint8_t> Visibility) noexcept;

} // namespace Enlighten
