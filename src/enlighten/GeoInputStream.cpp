#include "enlighten/GeoInputStream.h"

#include <algorithm>
#include <cstring>

namespace Geo
{

uint64_t GeoMemoryStream::Read(void* Target, uint64_t Size, uint64_t Count)
{
    const uint64_t Left = m_Bytes.size() - m_Position;

    if (Size == 0 || Count == 0)
    {
        return 0;
    }

    // Retail multiplies first; a count from a damaged file could wrap around.
    const bool bFits = Count <= Left / Size;
    const uint64_t Taken = bFits ? Size * Count : Left;

    memcpy(Target, m_Bytes.data() + m_Position, Taken);
    m_Position += Taken;
    m_bOk = m_bOk && bFits;

    return Taken / Size;
}

bool GeoMemoryStream::SetPosition(uint64_t Position)
{
    if (Position > m_Bytes.size())
    {
        m_bOk = false;
        return false;
    }

    m_Position = Position;

    return true;
}

} // namespace Geo
