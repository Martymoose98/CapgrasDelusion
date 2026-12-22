#include "game/PartPlace.h"

#include <algorithm>
#include <cmath>
#include <numbers>

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

namespace snow
{

CMatrix MakeTurnXyz(const CVector& Angles) noexcept
{
    return tp::K_MATH::MakeRotationZ(Angles.m_Z) * tp::K_MATH::MakeRotationY(Angles.m_Y) * tp::K_MATH::MakeRotationX(Angles.m_X);
}

CMatrix GetPlaceOfPart(const CMatrix& Bone, const PlayerPart& Part) noexcept
{
    static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;

    CMatrix Way = MakeTurnXyz(CVector{ Part.m_Angles[0], Part.m_Angles[1], Part.m_Angles[2] } * kRadiansPerDegree);
    Way.SetColumn(tp::K_MATH::kTranslationColumn, { Part.m_Offset[0], Part.m_Offset[1], Part.m_Offset[2] });

    return Bone * Way;
}

/** @brief The angles of a turn about z first, then about x, then about y. 0x1400E67E0 (read). */
static CVector GetAnglesYxz(const CMatrix& Matrix) noexcept
{
    const auto& Rows = Matrix.m_Rows;

    return { atan2f(-Rows[1][2], sqrtf(Rows[0][2] * Rows[0][2] + Rows[2][2] * Rows[2][2])), atan2f(Rows[0][2], Rows[2][2]),
             atan2f(Rows[1][0], Rows[1][1]) };
}

/** @brief The shorter way round, and not less than a little of it. 0x140346220 (read). */
static float LerpAngle(float From, float To, float Share) noexcept
{
    static constexpr float kFullTurn = 2.0f * std::numbers::pi_v<float>;
    static constexpr float kLeastStep = 0.002f; // 0x140AF7DB0

    const float Way = remainderf(To - From, kFullTurn);
    const float Step = std::min(std::max(fabsf(Way) * std::min(Share, 1.0f), kLeastStep), fabsf(Way));

    return Share > 0.0f ? From + copysignf(Step, Way) : From;
}

CMatrix BlendPlaces(const CMatrix& From, const CMatrix& To, float Share) noexcept
{
    const CVector First = GetAnglesYxz(From);
    const CVector Last = GetAnglesYxz(To);
    CMatrix Place = tp::K_MATH::MakeRotationY(LerpAngle(First.m_Y, Last.m_Y, Share)) *
                    tp::K_MATH::MakeRotationX(LerpAngle(First.m_X, Last.m_X, Share)) *
                    tp::K_MATH::MakeRotationZ(LerpAngle(First.m_Z, Last.m_Z, Share));

    Place.SetColumn(tp::K_MATH::kTranslationColumn, tp::K_MATH::Lerp(From.GetColumn(tp::K_MATH::kTranslationColumn),
                                                                    To.GetColumn(tp::K_MATH::kTranslationColumn), Share));

    return Place;
}

} // namespace snow
