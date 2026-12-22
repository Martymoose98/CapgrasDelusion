#include "game/ScriptWallLights.h"

#include <algorithm>

#include "cgl/collision/VectorMath.h"
#include "game/SnowEffectMan.h"

using cgl::collision::Cross;
using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

/** @brief Something that looks out of a wall and stands upright. 0x1406DB910 (read). */
static CMatrix MakePlace(const CVector& Point, const CVector& Normal) noexcept
{
    const CVector Ahead = tp::K_MATH::GetDirection(Normal);
    CVector Side = Cross({ 0.0f, 1.0f, 0.0f }, Ahead);
    Side = tp::K_MATH::GetLength(Side) > 0.0f ? tp::K_MATH::GetDirection(Side) : CVector{ 1.0f, 0.0f, 0.0f };

    CMatrix Place;
    Place.SetColumn(0, Side);
    Place.SetColumn(1, Cross(Ahead, Side));
    Place.SetColumn(2, Ahead);
    Place.SetColumn(tp::K_MATH::kTranslationColumn, Point);

    return Place;
}

ScriptWallLights& ScriptWallLights::GetInstance(void)
{
    static ScriptWallLights s_Instance;

    return s_Instance;
}

void ScriptWallLights::SetOn(bool Value) noexcept
{
    m_bIsOn = Value;

    if (!Value)
    {
        for (const Light& Old : m_Lights)
        {
            SnowEffectMan::GetInstance().Stop(Old.m_Effect, false);
        }

        m_Lights.clear();
    }
}

void ScriptWallLights::Touch(const CollisionHit& Wall)
{
    static constexpr const char* kEffect = "efC_blockade01"; // 0x140C8ED60

    const bool IsOfScript = (Wall.m_Instance & cgl::collision::CollisionManager::kPlacedShapesBit) != 0;

    if (!m_bIsOn || !Wall.m_bHit || !IsOfScript || Wall.m_Group != static_cast<int32_t>(CollisionGroup::CharacterWall))
    {
        return;
    }

    SnowEffectMan& Effects = SnowEffectMan::GetInstance();
    const CMatrix Place = MakePlace(Wall.m_Point, Wall.m_Normal);
    auto Known = std::find_if(m_Lights.begin(), m_Lights.end(), [&Wall](const Light& One) { return One.m_Wall == Wall.m_Instance; });

    if (Known == m_Lights.end())
    {
        Known = m_Lights.insert(Known, Light{ Wall.m_Instance });
    }

    Known->m_bIsTouched = true;

    if (tp::effect_lib::CEffect* const pEffect = Effects.Find(Known->m_Effect))
    {
        pEffect->SetTransform(Place);
    }
    else
    {
        Known->m_Effect = Effects.Create(kEffect, Place);
    }
}

void ScriptWallLights::Update(void) noexcept
{
    std::erase_if(m_Lights,
                  [](Light& One)
                  {
                      const bool IsOver = !One.m_bIsTouched;
                      One.m_bIsTouched = false;

                      if (IsOver)
                      {
                          SnowEffectMan::GetInstance().Stop(One.m_Effect, false);
                      }

                      return IsOver;
                  });
}

void ScriptWallLights::Clear(void) noexcept
{
    SetOn(false);
}
