#include "libtp/effect_lib/CRingBuff.h"

#include <algorithm>

namespace tp::effect_lib
{

void CRingBuff::Reset(uint32_t Capacity)
{
    m_Values.assign(Capacity, {});
    m_Next = 0;
    m_Count = 0;
}

void CRingBuff::Add(const Vector4& Value) noexcept
{
    const auto Capacity = static_cast<uint32_t>(m_Values.size());

    m_Values[m_Next] = Value;
    m_Next = (m_Next + 1) % Capacity;
    m_Count = std::min(m_Count + 1, Capacity);
}

void CRingBuff::Replace(uint32_t Back, const Vector4& Value) noexcept
{
    m_Values[(m_Next + m_Values.size() - 1 - Back) % m_Values.size()] = Value;
}

const Vector4& CRingBuff::Get(uint32_t Number) const noexcept
{
    return m_Values[(m_Next + m_Values.size() - m_Count + Number) % m_Values.size()];
}

} // namespace tp::effect_lib
