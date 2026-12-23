#include "game/ActionMarkers.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "capgras/Log.h"
#include "game/ActorMan.h"
#include "game/ActorPlayable.h"
#include "game/CAudioMan.h"
#include "game/CActorModelBase.h"
#include "game/CScriptMan.h"
#include "game/DamageInfo.h"
#include "game/GameDifficult.h"
#include "game/GameRandom.h"
#include "game/PlayableManager.h"
#include "game/ScriptCallbacks.h"
#include "game/SnowEffectMan.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr float kShakeSeconds = 0.1f; // 0x140196B70

ActionMarkers& ActionMarkers::GetInstance(void)
{
    static ActionMarkers s_Instance;

    return s_Instance;
}

int32_t ActionMarkers::Make(const ActionMarker& New)
{
    ActionMarker& Added = m_Markers.emplace_back(New);
    Added.m_MaxLife = std::max(New.m_MaxLife, 1);
    Added.m_Life = Added.m_MaxLife;

    return static_cast<int32_t>(m_Markers.size()) - 1;
}

void ActionMarkers::Start(CActor& Whose, float Seconds)
{
    static constexpr uint32_t kEffect = 300;

    m_Whose = Whose.GetHandle();
    m_Seconds = Seconds * snow::GameDifficult::GetInstance().Get().m_MarkerSeconds;
    m_SecondsLeft = m_Seconds;

    if (const CActor* const pDummy = ActorMan::GetInstance().Create(ActorMan::ClassNumber::CADummy, Whose.GetMatrix()))
    {
        m_Dummy = pDummy->GetHandle();
    }

    capgras::Log("%d marks for %.1f s, the first with a life of %d", static_cast<int32_t>(m_Markers.size()), m_Seconds,
                 m_Markers.empty() ? 0 : m_Markers.front().m_Life);

    for (ActionMarker& Next : m_Markers)
    {
        Next.m_Effect = SnowEffectMan::GetInstance().CreateByNumber(kEffect, GetPlace(Next));
    }
}

void ActionMarkers::SetLife(int32_t Marker, int32_t Life) noexcept
{
    m_Markers[static_cast<size_t>(Marker)].m_Life = std::max(Life, 1);
}

void ActionMarkers::Clear(void) noexcept
{
    m_Markers.clear();
    m_Whose = {};
    m_Dummy = {};
    m_Seconds = 0.0f;
    m_SecondsLeft = 0.0f;
}

void ActionMarkers::End(void)
{
    for (const ActionMarker& Next : m_Markers)
    {
        SnowEffectMan::GetInstance().Stop(Next.m_Effect, false);
    }

    if (CActor* const pDummy = CActor::Find(m_Dummy))
    {
        ActorMan::GetInstance().Remove(*pDummy);
    }

    Clear();
}

CMatrix ActionMarkers::GetPlace(const ActionMarker& Which) const noexcept
{
    const auto* const pWhose = dynamic_cast<const CActorModelBase*>(CActor::Find(m_Whose));

    if (pWhose == nullptr)
    {
        return CMatrix();
    }

    CMatrix Place = pWhose->GetPartPlace(Which.m_Part);
    Place.SetColumn(tp::K_MATH::kTranslationColumn, tp::K_MATH::Transform(Place, Which.m_Offset + Which.m_Shake));

    return Place;
}

void ActionMarkers::Break(ActionMarker& Which)
{
    static constexpr uint32_t kSound = 50;
    static constexpr uint32_t kEffect = 511;

    const CMatrix Place = GetPlace(Which);
    const CVector Middle = Place.GetColumn(tp::K_MATH::kTranslationColumn);
    CAudioMan::GetInstance().PlaySe(kSound, &Middle);
    SnowEffectMan::GetInstance().Stop(Which.m_Effect, false);
    SnowEffectMan::GetInstance().CreateByNumber(kEffect, Place);

    const bool IsLast = std::none_of(m_Markers.begin(), m_Markers.end(), [](const ActionMarker& Next) { return Next.m_Life > 0; });

    if (CActor* const pWhose = CActor::Find(m_Whose); IsLast && pWhose != nullptr)
    {
        capgras::Log("the last mark is broken, %.1f s before its time was over", m_SecondsLeft);
        End();
        pWhose->HandleMessage({ ActorMessage::kMarkIsBroken });
    }
}

bool ActionMarkers::TakeHit(int32_t Marker, const DamageInfo& Hit)
{
    const CActor* const pAttacker = CActor::Find(Hit.m_Attacker);
    const bool IsPlayers = pAttacker != nullptr && pAttacker->GetMaster() == snow::PlayableManager::GetInstance().GetPlayer();
    const uint32_t Pause = CScriptMan::GetInstance().GetPause();
    CActor* const pWhose = CActor::Find(m_Whose);

    if (!IsPlayers || pWhose == nullptr || (Pause & CScriptMan::Pause_Marks) != 0 || Marker < 0 ||
        static_cast<size_t>(Marker) >= m_Markers.size() || m_Markers[static_cast<size_t>(Marker)].m_Life <= 0)
    {
        return false;
    }

    static constexpr float kRateOfCommand127 = 0.5f; // 0x140196B60

    ActionMarker& Which = m_Markers[static_cast<size_t>(Marker)];
    const int32_t Lost = Hit.IsOfCommand127() ? static_cast<int32_t>(static_cast<float>(Hit.m_Life) * kRateOfCommand127) : Hit.m_Life;
    Which.m_Life -= Lost;
    pWhose->HandleMessage({ ActorMessage::kMarkIsHit, nullptr, Lost });

    if (Which.m_Life <= 0)
    {
        Break(Which);

        return true;
    }

    const auto DrawSide = [](void) { return (GameRandom::Get() & 1) != 0 ? -1.0f : 1.0f; };
    Which.m_ShakeSeconds = kShakeSeconds;
    Which.m_ShakeSide = DrawSide();
    Which.m_ShakeUp = DrawSide();

    return true;
}

void ActionMarkers::Update(float Seconds)
{
    static constexpr float kShake = 0.1f; // metres, 0x140196B80
    static constexpr float kTurn = 2.0f * std::numbers::pi_v<float>;
    static constexpr int32_t kTimeIsOver = 242; // for scripts

    if (m_Markers.empty())
    {
        return;
    }

    CActor* const pWhose = CActor::Find(m_Whose);

    if (pWhose == nullptr)
    {
        End();

        return;
    }

    m_SecondsLeft = std::max(m_SecondsLeft - Seconds, 0.0f);

    if (m_Seconds > 0.0f && m_SecondsLeft <= 0.0f)
    {
        capgras::Log("the time of the marks is over, and the first still has a life of %d", m_Markers.front().m_Life);
        End();
        pWhose->HandleMessage({ ActorMessage::kMarkIsOver });
        ScriptCallbacks::GetInstance().AnnounceMessage(kTimeIsOver);

        return;
    }

    for (ActionMarker& Next : m_Markers)
    {
        Next.m_ShakeSeconds = std::max(Next.m_ShakeSeconds - Seconds, 0.0f);
        const float Swing = std::sin((1.0f - Next.m_ShakeSeconds / kShakeSeconds) * kTurn) * kShake;
        Next.m_Shake = Next.m_ShakeSeconds > 0.0f ? CVector{ Next.m_ShakeSide * Swing, Next.m_ShakeUp * Swing, 0.0f } : CVector{};

        if (tp::effect_lib::CEffect* const pEffect = SnowEffectMan::GetInstance().Find(Next.m_Effect))
        {
            pEffect->SetTransform(GetPlace(Next));
        }
    }

    CActor* const pDummy = CActor::Find(m_Dummy);

    if (pDummy == nullptr)
    {
        return;
    }

    // Ours: so that it is where it is hit, for those who only ask for its place.
    pDummy->SetMatrix(GetPlace(m_Markers.front()));

    snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    if (pPlayer == nullptr)
    {
        return;
    }

    const auto IsNear = [this, pPlayer](const ActionMarker& Next)
    {
        static constexpr float kNear = 10.0f; // metres, in 0x14036D220 (read)

        const CVector Way = GetPlace(Next).GetColumn(tp::K_MATH::kTranslationColumn) - pPlayer->GetPosition();

        return Next.m_Life > 0 && tp::K_MATH::GetLength(Way) < kNear;
    };

    const auto Near = std::find_if(m_Markers.begin(), m_Markers.end(), IsNear);

    if (Near != m_Markers.end())
    {
        pPlayer->AimAtMark(*pDummy, static_cast<int32_t>(Near - m_Markers.begin()));
    }
}

CActorCADummy::CActorCADummy(void)
{
    SetKind(Kind_Enemy);
    m_Weight = 99999.0f;
}

int32_t CActorCADummy::GetHitBallCount(void) const noexcept
{
    return static_cast<int32_t>(ActionMarkers::GetInstance().GetMarkers().size());
}

float CActorCADummy::GetHitBallRadius(int32_t Ball) const noexcept
{
    const std::vector<ActionMarker>& Markers = ActionMarkers::GetInstance().GetMarkers();
    const bool IsThere = Ball >= 0 && static_cast<size_t>(Ball) < Markers.size() && Markers[static_cast<size_t>(Ball)].m_Life > 0;

    return IsThere ? Markers[static_cast<size_t>(Ball)].m_Radius : 0.0f;
}

CVector CActorCADummy::GetHitBallCenter(int32_t Ball) const noexcept
{
    const ActionMarkers& All = ActionMarkers::GetInstance();
    const bool IsThere = Ball >= 0 && static_cast<size_t>(Ball) < All.GetMarkers().size();

    return IsThere ? All.GetPlace(All.GetMarkers()[static_cast<size_t>(Ball)]).GetColumn(tp::K_MATH::kTranslationColumn) : GetWaist();
}

bool CActorCADummy::TakeHit(DamageInfo& Hit, DamageResult& Result, int32_t Ball)
{
    const bool HasCounted = ActionMarkers::GetInstance().TakeHit(Ball, Hit);
    Result.m_Flags = HasCounted ? DamageResult_Life : DamageResult_None;

    return HasCounted;
}
