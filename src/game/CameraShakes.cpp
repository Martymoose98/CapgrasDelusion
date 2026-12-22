#include "game/CameraShakes.h"

#include <numbers>

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

void CameraShakes::Start(ShakeLayer Layer, const CameraShakeParam& Param, float Strength) noexcept
{
    static constexpr float kHalfTurn = std::numbers::pi_v<float>;

    if (!m_bIsEnabled)
    {
        return;
    }

    Both& Which = m_Layers[static_cast<size_t>(Layer)];
    Which.m_Place.Start(Param.m_Place, Strength);
    Which.m_Turn.Start(Param.m_Turn, Strength * kHalfTurn);
}

void CameraShakes::Stop(ShakeLayer Layer, float Seconds) noexcept
{
    Both& Which = m_Layers[static_cast<size_t>(Layer)];
    Which.m_Place.Stop(Seconds);
    Which.m_Turn.Stop(Seconds);
}

void CameraShakes::StopAll(void) noexcept
{
    for (Both& Each : m_Layers)
    {
        Each.m_Place.Stop(0.0f);
        Each.m_Turn.Stop(0.0f);
    }
}

void CameraShakes::Update(CMatrix& Matrix, float Seconds) noexcept
{
    for (Both& Each : m_Layers)
    {
        if (!Each.m_Place.IsActive() && !Each.m_Turn.IsActive())
        {
            continue;
        }

        const CVector Turn = Each.m_Turn.GetAmplitude();

        if (const std::optional<Shake::Step> Step = Each.m_Turn.Update(Seconds))
        {
            // The first amplitude is that of the turn to the sides and goes by the second sine, and the other way round.
            const float Pitch = Step->m_Sines.m_X * Turn.m_Y * Step->m_Strength;
            const float Yaw = Step->m_Sines.m_Y * Turn.m_X * Step->m_Strength;
            const float Roll = Step->m_Sines.m_Z * Turn.m_Z * Step->m_Strength;

            const CVector Eye = Matrix.GetColumn(tp::K_MATH::kTranslationColumn);
            Matrix.SetColumn(tp::K_MATH::kTranslationColumn, {});
            Matrix = Matrix * (tp::K_MATH::MakeRotationX(Pitch) * tp::K_MATH::MakeRotationY(Yaw) * tp::K_MATH::MakeRotationZ(Roll));
            Matrix.SetColumn(tp::K_MATH::kTranslationColumn, Eye);
        }

        const CVector Place = Each.m_Place.GetAmplitude();

        if (const std::optional<Shake::Step> Step = Each.m_Place.Update(Seconds))
        {
            const CVector Local = { Step->m_Sines.m_X * Place.m_X, Step->m_Sines.m_Y * Place.m_Y, Step->m_Sines.m_Z * Place.m_Z };
            const CVector Eye = Matrix.GetColumn(tp::K_MATH::kTranslationColumn);
            const CVector Way = Matrix.GetColumn(0) * Local.m_X + Matrix.GetColumn(tp::K_MATH::kUpColumn) * Local.m_Y +
                                Matrix.GetColumn(tp::K_MATH::kForwardColumn) * Local.m_Z;
            Matrix.SetColumn(tp::K_MATH::kTranslationColumn, Eye + Way * Step->m_Strength);
        }
    }
}
