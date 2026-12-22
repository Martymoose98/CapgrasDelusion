#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

#include "libtp/thread/Thread.h"

namespace tp::res
{

/**
 * @brief How much of the files may be read and not yet unpacked: whoever reads waits here for those who unpack. Retail has a pool of 31
 * buffers of 1 to 512 KB, 7.4 MB in all (0x1408EB490 with 0x14086D1F8, read); ours only counts, and the pieces are vectors.
 */
class PieceBudget
{
public:
    static constexpr size_t kLargestPiece = 0x80000;
    static constexpr size_t kBytes = 4 * 0x400 + 7 * 0x10000 + 12 * 0x40000 + 8 * kLargestPiece;

    /** @brief Waits until so much is free. */
    void Take(size_t Size) noexcept;
    void GiveBack(size_t Size) noexcept;

private:
    thread::Mutex m_Lock;
    thread::ConditionVariable m_HasMore;
    size_t m_Free = kBytes;
};

/**
 * @brief What is stored of one file, on its way from the thread that reads to one that unpacks: 0x1408EBE40 puts a piece in, 0x1408EBD80
 * takes one out (read). Retail's knows the size and ends by itself; ours is told, so that an error ends it too.
 */
class PieceStream
{
public:
    using Piece = std::vector<uint8_t>;

    explicit PieceStream(PieceBudget& Budget) noexcept : m_Budget(Budget) {}

    void Put(Piece&& New);

    /** @brief Nothing more comes. */
    void End(void);

    /** @brief The next piece, once it is there; empty after the last one. What was taken before is free again. */
    Piece Take(void);

private:
    PieceBudget& m_Budget;
    thread::Mutex m_Lock;
    thread::ConditionVariable m_HasMore;
    std::deque<Piece> m_Pieces;
    size_t m_TakenSize = 0;
    bool m_bHasEnded = false;
};

} // namespace tp::res
