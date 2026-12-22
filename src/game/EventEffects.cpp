#include "game/EventEffects.h"

#include <numbers>
#include <utility>

#include "game/SnowEffectMan.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr float kFramesPerSecond = 60.0f;
static constexpr float kSecondsPerFrame = 1.0f / kFramesPerSecond;
static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;

static CVector ToVector(const float (&Values)[3]) noexcept
{
    return { Values[0], Values[1], Values[2] };
}

void EventEffects::Add(const EventBlock& Block, int32_t Cut)
{
    for (const EventEffect& Line : Block.m_Effects)
    {
        m_Effects.push_back({ Line, Cut, {} });
    }
}

void EventEffects::Add(const EventCutEffect& Source, int32_t Cut)
{
    const char* const pName = Source.m_Name.Get();
    const char* const pPath = Source.m_PathFile.Get();

    EventEffect Line;
    Line.m_Name = pName != nullptr ? pName : "";
    Line.m_Number = Source.m_Number;
    Line.m_PathFile = pPath != nullptr ? pPath : "";
    Line.m_Start = static_cast<float>(Source.m_StartFrame) * kSecondsPerFrame;
    Line.m_End = static_cast<float>(Source.m_EndFrame) * kSecondsPerFrame;
    Line.m_PathOffset = static_cast<float>(Source.m_PathOffset) * kSecondsPerFrame;
    Line.m_Place.m_Offset = ToVector(Source.m_Offset);
    Line.m_Place.m_Angles = ToVector(Source.m_Rotation) * kRadiansPerDegree;
    Line.m_Place.m_Scale = ToVector(Source.m_Scale);
    m_Effects.push_back({ std::move(Line), Cut, {} });
}

void EventEffects::Load(const std::string& Folder)
{
    for (const Entry& Effect : m_Effects)
    {
        m_Paths.Load(Folder, Effect.m_Line.m_PathFile);
    }
}

void EventEffects::SetShown(int32_t Cut, const EventSwitch& Switch) noexcept
{
    for (Entry& Effect : m_Effects)
    {
        if (Effect.m_Cut == Cut && Effect.m_Line.m_Name.empty() && Effect.m_Line.m_Number == Switch.m_Number &&
            Effect.m_Line.m_Index == Switch.m_Index)
        {
            Effect.m_bIsShown = Switch.m_bIsOn;
        }
    }
}

/** @brief Its line places it in what the animation or the actor says. One that is over by itself begins again, as in retail. */
void EventEffects::Move(Entry& Effect, float Seconds, const ActorFinder& FindActor)
{
    SnowEffectMan& Effects = SnowEffectMan::GetInstance();
    const EventEffect& Line = Effect.m_Line;
    CMatrix Moved;

    if (!Line.m_Model.empty())
    {
        const CActorModelBase* const pActor = FindActor(Line, Effect.m_Cut);

        // Without the actor retail does not even make it.
        if (pActor == nullptr)
        {
            return;
        }

        Moved = tp::K_MATH::RemoveScale(Line.m_Part >= 0 ? pActor->GetPartPlace(Line.m_Part) : pActor->GetMatrix());
    }
    else if (!m_Paths.GetMatrix(Line.m_PathFile, Seconds + Line.m_PathOffset, Moved))
    {
        Moved.SetColumn(tp::K_MATH::kTranslationColumn, Line.m_Point);
    }

    const CMatrix Place = Line.m_Place.GetMatrix() * Moved;

    if (!Effects.IsPlaying(Effect.m_Effect))
    {
        Effect.m_Effect = Line.m_Name.empty() ? Effects.CreateByNumber(static_cast<uint32_t>(Line.m_Number), Place)
                                              : Effects.Create(Line.m_Name.c_str(), Place);
    }

    if (tp::effect_lib::CEffect* const pEffect = Effects.Find(Effect.m_Effect))
    {
        const CVector& Size = Line.m_Place.m_Scale;
        pEffect->SetTransform(Place);
        pEffect->SetShown(Effect.m_bIsShown);
        pEffect->SetScale({ Size.m_X, Size.m_Y, Size.m_Z, 0.0f });
    }
}

void EventEffects::Update(int32_t Cut, float SceneSeconds, float CutSeconds, const ActorFinder& FindActor)
{
    for (Entry& Effect : m_Effects)
    {
        const float Now = Effect.m_Cut == 0 ? SceneSeconds : CutSeconds;
        const bool IsOn = (Effect.m_Cut == 0 || Effect.m_Cut == Cut) && Effect.m_Line.m_Start <= Now && Now <= Effect.m_Line.m_End;

        if (IsOn)
        {
            Move(Effect, Now, FindActor);
        }
        else if (Effect.m_Cut == 0 || Effect.m_Cut == Cut)
        {
            SnowEffectMan::GetInstance().Stop(Effect.m_Effect, false);
        }
    }
}

void EventEffects::EndCut(int32_t Cut) noexcept
{
    for (Entry& Effect : m_Effects)
    {
        if (Effect.m_Cut == Cut)
        {
            SnowEffectMan::GetInstance().Stop(Effect.m_Effect, true);
            Effect.m_Effect = {};
            Effect.m_bIsShown = true;
        }
    }
}

void EventEffects::Clear(void) noexcept
{
    for (const Entry& Effect : m_Effects)
    {
        SnowEffectMan::GetInstance().Stop(Effect.m_Effect, true);
    }

    m_Effects.clear();
    m_Paths.Clear();
}
