#include "game/FootSteps.h"

#include "game/ActionCommands.h"
#include "game/ActorActionBody.h"
#include "game/CollisionWorld.h"
#include "game/FootStepPrinter.h"
#include "game/GroundMaterials.h"

namespace snow
{

using command::FootStepReserve;
using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

/** @brief The ground under a foot, or under the actor for null. 0x1406B2910 (read). */
static CollisionHit FindGround(const ActorActionBody& Actor, const char* Foot)
{
    static constexpr float kAbove = 0.5f;
    static constexpr float kMoreDepth = 1.0f;
    static constexpr CVector kUp = { 0.0f, 1.0f, 0.0f };
    static constexpr CVector kDown = { 0.0f, -1.0f, 0.0f };

    const CMatrix Place = Foot != nullptr ? Actor.GetBonePlace(Actor.FindBone(Foot)) : Actor.GetMatrix();
    const CVector From = Place.GetColumn(tp::K_MATH::kTranslationColumn) + kUp * kAbove;

    return CollisionWorld::GetInstance().CheckRay(From, kDown, Actor.GetRunnerSpec().m_FootDepth_maybe + kMoreDepth,
                                                  ToMask(CollisionGroup::Floor));
}

/** @brief Dust or a splash, and a sound, as the ground has them. 494: 0x1406C3100 (read). */
static void TakeStep(ActorActionBody& Actor, const FootStepReserve& Step)
{
    static constexpr const char* kFeet[] = { "LEFTFOOT", "RIGHTFOOT", nullptr };

    if (Step.m_Foot > FootStepReserve::Foot::Both)
    {
        return;
    }

    const CollisionHit Ground = FindGround(Actor, kFeet[static_cast<size_t>(Step.m_Foot)]);

    if (!Ground.m_bHit)
    {
        return;
    }

    const GroundMaterials& Materials = GroundMaterials::GetInstance();
    const GroundSettings& Settings = Materials.GetSettings();
    const GroundMaterial Material = GroundMaterials::ToMaterial(Ground.m_Material);
    const EffectLook* const pLook =
        Step.m_bAlwaysEffects != 0 || !Settings.m_bHidesFootEffects ? Materials.FindEffect(Step.m_Effects.Get(), Material) : nullptr;

    if (pLook != nullptr)
    {
        CMatrix Place = Actor.GetMatrix();
        CVector Point = Ground.m_Point;

        if (Step.m_Foot == FootStepReserve::Foot::Both)
        {
            Place = StandOn(Ground.m_Normal, Place.GetColumn(tp::K_MATH::kForwardColumn));
        }

        if (Material == GroundMaterial::Water && !Settings.m_bIgnoresWater)
        {
            Point.m_Y = Settings.m_WaterHeight;
        }

        Place.SetColumn(tp::K_MATH::kTranslationColumn, Point);
        Actor.GetEffects().StartAt(*pLook, Place);
    }

    if (const char* const pSound = Materials.FindStepSound(Step.m_Sounds.Get(), Material))
    {
        Actor.PlaySe(pSound);
    }

    if (Step.m_bPrints == 0)
    {
        return;
    }

    for (size_t Foot = 0; Foot < Actor.GetFeet().size(); ++Foot)
    {
        if (Step.m_Foot == FootStepReserve::Foot::Both || Step.m_Foot == static_cast<FootStepReserve::Foot>(Foot))
        {
            const CVector Forward = Actor.GetBonePlace(Actor.FindBone(kFeet[Foot])).GetColumn(tp::K_MATH::kForwardColumn);
            FootStepPrinter::GetInstance().TakeStep(Actor, Actor.GetFeet()[Foot], Forward, FindGround(Actor, kFeet[Foot]),
                                                    Step.m_Prints.Get());
        }
    }
}

void FootStepWork::Update(ActorActionBody& Actor)
{
    std::erase_if(m_Steps,
                  [&Actor](const FootStepReserve* pStep)
                  {
                      if (!Actor.IsAtFrame(pStep->m_Frame))
                      {
                          return false;
                      }

                      if (!Actor.IsAtFrame(pStep->m_LastFrame))
                      {
                          TakeStep(Actor, *pStep);
                      }

                      return true;
                  });
}

static void ReserveFootStep(tp::fwk::ActionCommandExecutorBase& Executor, const tp::fwk::ActionCommand& Command)
{
    static constexpr uint8_t kScopes = 2; // retail does nothing for the few commands that have another one

    const FootStepReserve& Step = Command.As<FootStepReserve>();

    if (Step.m_Scope < kScopes)
    {
        static_cast<ActionCommandExecutor&>(Executor).GetActor().GetFootStepWork(Step.m_Scope != 0).Add(Step);
    }
}

void AddFootStepCommands(std::span<tp::fwk::ActionCommandExecutorBase::Handler> Handlers) noexcept
{
    Handlers[FootStepReserve::kType] = &ReserveFootStep;
}

} // namespace snow
