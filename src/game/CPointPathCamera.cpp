#include "game/CPointPathCamera.h"

#include <numbers>

#include "libtp/math/VectorMath.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;
using tp::K_MATH::kForwardColumn;
using tp::K_MATH::kLeftColumn;
using tp::K_MATH::kTranslationColumn;
using tp::K_MATH::kUpColumn;

CPointPathCamera& CPointPathCamera::GetInstance(void)
{
    static CPointPathCamera s_Instance;

    return s_Instance;
}

void CPointPathCamera::Start(const PathFile::Way& Way, float Speed, bool Loops)
{
    m_Way = PathPlayer(Way, Speed, Loops);
    m_pTarget = nullptr;
}

void CPointPathCamera::LookAt(const PathPlayer* pTarget, const CVector& Offset) noexcept
{
    m_pTarget = pTarget;
    m_TargetOffset = Offset;
}

void CPointPathCamera::Stop(void) noexcept
{
    m_Way = {};
    m_pTarget = nullptr;
}

CVector CPointPathCamera::GetTarget(void) const noexcept
{
    return m_Matrix.GetColumn(kTranslationColumn) + m_Matrix.GetColumn(kForwardColumn) * m_Distance;
}

/** @brief From a place to another, with the head up. 0x14033EF20 (measured in retail's code). */
static CMatrix MakeLookAt(const CVector& From, const CVector& To, const CVector& Up) noexcept
{
    const CVector Ahead = tp::K_MATH::Normalize(To - From);
    const CVector Left = tp::K_MATH::Normalize(tp::K_MATH::Cross(Up, Ahead));

    CMatrix Matrix;
    Matrix.SetColumn(kLeftColumn, Left);
    Matrix.SetColumn(kUpColumn, tp::K_MATH::Cross(Ahead, Left));
    Matrix.SetColumn(kForwardColumn, Ahead);
    Matrix.SetColumn(kTranslationColumn, From);

    return Matrix;
}

void CPointPathCamera::Calculate(bool IsActive, float Seconds)
{
    static constexpr float kFieldOfView = 50.0f;
    static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;

    if (!IsActive)
    {
        return;
    }

    CMatrix Matrix = m_Way.GetMatrix();

    if (m_pTarget != nullptr)
    {
        const CVector Target = m_pTarget->GetMatrix().GetColumn(kTranslationColumn) + m_TargetOffset;
        Matrix = MakeLookAt(Matrix.GetColumn(kTranslationColumn), Target, Matrix.GetColumn(kUpColumn));
    }

    const float FieldOfView = m_Way.GetValue(CpfKey::Value_FieldOfView, kFieldOfView);
    m_Way.Advance(Seconds);
    m_Matrix = m_Place * Matrix;
    m_FieldOfView = (FieldOfView > 0.0f ? FieldOfView : kFieldOfView) * kRadiansPerDegree;
}
