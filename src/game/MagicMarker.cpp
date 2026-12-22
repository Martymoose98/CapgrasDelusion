#include "game/MagicMarker.h"

#include <algorithm>

#include "game/ActorPlayable.h"
#include "game/ActorWhiteBook.h"
#include "game/CCamera.h"
#include "game/PlaceMath.h"
#include "game/PlayableManager.h"
#include "game/SnowEffectMan.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

namespace snow
{

void MagicMarker::Show(const CVector& Direction, bool IsSudden) noexcept
{
    m_Direction = Direction;
    m_Opacity.m_Goal = 1.0f;
    m_Opacity.m_Value = IsSudden ? 1.0f : m_Opacity.m_Value;
}

void MagicMarker::Remove(void) noexcept
{
    SnowEffectMan::GetInstance().Stop(m_Effect, true);
    m_Effect = {};
    m_Opacity.m_Value = 0.0f;
    m_Opacity.m_Goal = 0.0f;
    m_Direction = {};
}

void MagicMarker::Update(const ActorPlayable& Player, float Seconds)
{
    static constexpr float kFramesPerSecond = 60.0f;
    static constexpr float kNothing = 0.001f;
    static constexpr CVector kUp = { 0.0f, 1.0f, 0.0f };

    m_Opacity.Step(Seconds * kFramesPerSecond);

    if (m_Opacity.m_Goal <= 0.0f && m_Opacity.m_Value <= kNothing)
    {
        if (tp::K_MATH::HasLength(m_Direction))
        {
            Remove();
        }

        return;
    }

    const ActorWhiteBook* const pBook = PlayableManager::GetInstance().GetBook();

    if (m_pSpec == nullptr || pBook == nullptr || !tp::K_MATH::HasLength(m_Direction))
    {
        return;
    }

    const bool IsAtBook = m_pSpec->m_Base == MagicMarkerSpec::Base::Book;
    const float Side = IsAtBook && pBook->GetSide() == ActorWhiteBook::Side::Right ? -1.0f : 1.0f;
    const CVector Offset = { m_pSpec->m_Offset[0] * Side, m_pSpec->m_Offset[1], m_pSpec->m_Offset[2] };
    const CMatrix Base = IsAtBook ? pBook->GetWaistMatrix() : Player.GetWaistMatrix();
    const CVector Middle = Base.GetColumn(tp::K_MATH::kTranslationColumn);
    CMatrix Place = LookAlong(tp::K_MATH::Normalize(m_Direction), kUp, Middle);
    Place.SetColumn(tp::K_MATH::kTranslationColumn, tp::K_MATH::Transform(m_pSpec->m_bByBase != 0 ? Base : Place, Offset));

    SnowEffectMan& Effects = SnowEffectMan::GetInstance();

    if (!Effects.IsPlaying(m_Effect) && m_Opacity.m_Goal > 0.0f)
    {
        m_Effect = Effects.Create(m_pSpec->m_Effect.Get(), Place);
    }

    if (tp::effect_lib::CEffect* const pEffect = Effects.Find(m_Effect))
    {
        const CVector Eye = CameraManager::GetInstance().GetMatrix().GetColumn(tp::K_MATH::kTranslationColumn);
        const auto& Distances = m_pSpec->m_Distances;
        const float Share = std::clamp((tp::K_MATH::GetLength(Eye - Middle) - Distances[0]) / (Distances[1] - Distances[0]), 0.0f, 1.0f);
        const float Size = m_pSpec->m_Sizes[0] + (m_pSpec->m_Sizes[1] - m_pSpec->m_Sizes[0]) * Share;

        pEffect->SetTransform(Place);
        pEffect->SetColor({ 1.0f, 1.0f, 1.0f, std::clamp(m_Opacity.m_Value, 0.0f, 1.0f) });
        pEffect->SetScale({ Size, Size, Size, Size });
    }
}

} // namespace snow
