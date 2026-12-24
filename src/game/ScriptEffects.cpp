#include "game/ScriptEffects.h"

#include "capgras/Log.h"
#include "game/CCamera.h"
#include "game/GameRandom.h"
#include "game/SnowEffectMan.h"

using tp::effect_lib::CEffect;
using tp::effect_lib::CEffectHandle;
using tp::K_MATH::CMatrix;

ScriptEffects& ScriptEffects::GetInstance(void)
{
    static ScriptEffects s_Instance;

    return s_Instance;
}

CEffectHandle ScriptEffects::Make(int32_t Number, const CMatrix& Where)
{
    static constexpr float kLeastSpeed = 0.95f; // 0x140ACF140
    static constexpr float kSpeedRange = 0.1f;  // 0x140BA9720

    SnowEffectMan& Effects = SnowEffectMan::GetInstance();
    const CEffectHandle New = Effects.CreateByNumber(static_cast<uint32_t>(Number), Where);

    if (CEffect* const pEffect = Effects.Find(New))
    {
        const float Chance = static_cast<float>(GameRandom::Get()) / static_cast<float>(GameRandom::kGreatest);
        pEffect->SetSpeed(kLeastSpeed + Chance * kSpeedRange);
    }

    return New;
}

void ScriptEffects::Start(int32_t Place, int32_t Number, const CMatrix& Where)
{
    if (Place < 0 || Place >= kSingleCount)
    {
        return;
    }

    const CEffectHandle New = Make(Number, Where);
    Stop(Place);

    if (SnowEffectMan::GetInstance().Find(New) == nullptr)
    {
        capgras::Log("the script's effect %d is not there", Number);
    }

    m_Single[static_cast<size_t>(Place)] = New;
}

void ScriptEffects::StartInGroup(int32_t Group, int32_t Number, const CMatrix& Where)
{
    if (Group >= 0 && Group < kGroupCount)
    {
        m_Groups[static_cast<size_t>(Group)].push_back({ Make(Number, Where) });
    }
}

void ScriptEffects::StartAtCamera(int32_t Group, int32_t Number)
{
    if (Group >= 0 && Group < kGroupCount)
    {
        m_Groups[static_cast<size_t>(Group)].push_back({ Make(Number, CameraManager::GetInstance().GetMatrix()), true });
    }
}

void ScriptEffects::FollowCamera(void) const noexcept
{
    const CMatrix& Camera = CameraManager::GetInstance().GetMatrix();

    for (const std::vector<Item>& Group : m_Groups)
    {
        for (const Item& One : Group)
        {
            if (CEffect* const pEffect = One.m_bIsAtCamera ? SnowEffectMan::GetInstance().Find(One.m_Effect) : nullptr)
            {
                pEffect->SetTransform(Camera);
            }
        }
    }
}

void ScriptEffects::Stop(int32_t Place) noexcept
{
    if (Place >= 0 && Place < kSingleCount)
    {
        SnowEffectMan::GetInstance().Stop(m_Single[static_cast<size_t>(Place)], false);
        m_Single[static_cast<size_t>(Place)] = {};
    }
}

void ScriptEffects::StopGroup(int32_t Group) noexcept
{
    if (Group < 0 || Group >= kGroupCount)
    {
        return;
    }

    for (const Item& One : m_Groups[static_cast<size_t>(Group)])
    {
        SnowEffectMan::GetInstance().Stop(One.m_Effect, false);
    }

    m_Groups[static_cast<size_t>(Group)].clear();
}

void ScriptEffects::SetScale(int32_t Place, float Scale) noexcept
{
    CEffect* const pEffect =
        Place >= 0 && Place < kSingleCount ? SnowEffectMan::GetInstance().Find(m_Single[static_cast<size_t>(Place)]) : nullptr;

    if (pEffect != nullptr)
    {
        pEffect->SetScale({ Scale, Scale, Scale, Scale });
    }
}

bool ScriptEffects::GetPlace(int32_t Place, CMatrix& Where) const noexcept
{
    const CEffect* const pEffect =
        Place >= 0 && Place < kSingleCount ? SnowEffectMan::GetInstance().Find(m_Single[static_cast<size_t>(Place)]) : nullptr;

    if (pEffect != nullptr)
    {
        Where = pEffect->GetTransform();
    }

    return pEffect != nullptr;
}

void ScriptEffects::Clear(void) noexcept
{
    m_Single.fill({});

    for (std::vector<Item>& Group : m_Groups)
    {
        Group.clear();
    }
}
