#include "libtp/rs/SystemBuffers.h"

#include <cstring>

namespace tp::rs
{

Matrix3x4::Matrix3x4(const K_MATH::CMatrix& Source) noexcept
{
    memcpy(m_Rows, Source.m_Rows, sizeof(m_Rows));
}

} // namespace tp::rs
