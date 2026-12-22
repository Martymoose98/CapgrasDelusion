#include "libtp/res/PieceStream.h"

#include <utility>

namespace tp::res
{

void PieceBudget::Take(size_t Size) noexcept
{
    m_Lock.Lock();

    while (m_Free < Size)
    {
        m_HasMore.Wait(m_Lock);
    }

    m_Free -= Size;
    m_Lock.Unlock();
}

void PieceBudget::GiveBack(size_t Size) noexcept
{
    m_Lock.Lock();
    m_Free += Size;
    m_Lock.Unlock();
    m_HasMore.NotifyAll();
}

void PieceStream::Put(Piece&& New)
{
    // Of what was put in before, all can be unpacked without this thread: the wait ends.
    m_Budget.Take(New.size());

    m_Lock.Lock();
    m_Pieces.push_back(std::move(New));
    m_Lock.Unlock();
    m_HasMore.NotifyOne();
}

void PieceStream::End(void)
{
    m_Lock.Lock();
    m_bHasEnded = true;
    m_Lock.Unlock();
    m_HasMore.NotifyOne();
}

PieceStream::Piece PieceStream::Take(void)
{
    m_Budget.GiveBack(std::exchange(m_TakenSize, 0));

    Piece Next;
    m_Lock.Lock();

    while (m_Pieces.empty() && !m_bHasEnded)
    {
        m_HasMore.Wait(m_Lock);
    }

    if (!m_Pieces.empty())
    {
        Next = std::move(m_Pieces.front());
        m_Pieces.pop_front();
    }

    m_Lock.Unlock();
    m_TakenSize = Next.size();

    return Next;
}

} // namespace tp::res
