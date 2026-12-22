#include "game/ActionDamage.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "capgras/Log.h"
#include "game/ActorActionBody.h"
#include "game/DamageMan.h"

namespace snow
{

using command::ActionPlace;
using command::DamageHitSpec;
using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr float kSecondsPerFrame = 0.016666668f;

CMatrix GetActionPlace(const CActorModelBase& Actor, const ActionPlace& Place) noexcept
{
    CMatrix Matrix = Actor.GetMatrix();

    switch (Place.m_Owner)
    {
    case ActionPlace::Owner::Waist:
        Matrix.SetColumn(tp::K_MATH::kTranslationColumn, Actor.GetWaist());
        break;

    case ActionPlace::Owner::Bone:
        if (const char* const pBone = Place.m_Bone.Get(); pBone != nullptr)
        {
            Matrix = Actor.GetBonePlace(Actor.FindBone(pBone));
        }

        break;

    case ActionPlace::Owner::Part:
        Matrix = Actor.GetPartPlace(Place.m_Part);
        break;

    default:
        break;
    }

    if (Place.m_bStays != 0 || Place.m_bOnFloor != 0)
    {
        capgras::NotBuilt(0x140619A00, "places of an action that stay behind, or that are on the floor");
    }

    const float Length = Actor.GetWeaponEffectSize();
    const CVector Offset = { Place.m_Offset[0] + Place.m_WeaponOffset[0] * Length, Place.m_Offset[1] + Place.m_WeaponOffset[1] * Length,
                             Place.m_Offset[2] + Place.m_WeaponOffset[2] * Length };
    Matrix.SetColumn(tp::K_MATH::kTranslationColumn, tp::K_MATH::Transform(Matrix, Offset));

    return Matrix;
}

/** @brief The numbers of DamageInfo::m_Kind begin at 1. */
static int32_t GetKind(const DamageHitSpec& Spec) noexcept
{
    return static_cast<int32_t>(Spec.m_Kind) + 1;
}

/** @brief 0x140371D40 (read). */
static uint32_t GetFlags(const DamageHitSpec& Spec) noexcept
{
    static constexpr uint32_t kStrengths[] = { 0, DamageFlag_Middle, DamageFlag_Heavy };
    static constexpr uint32_t kBullets[] = { 0, DamageFlag_HitsBullet, DamageFlag_HitsBullets };
    static constexpr uint32_t kThrows[] = { 0, DamageFlag_Throws, DamageFlag_ThrowsFar };

    const auto Pick = [](const uint32_t (&Flags)[3], uint8_t Index) { return Index < std::size(Flags) ? Flags[Index] : 0u; };
    const auto If = [](uint8_t Switch, uint32_t Flag) { return Switch != 0 ? Flag : 0u; };

    return Pick(kStrengths, Spec.m_Strength) | Pick(kBullets, Spec.m_Bullets) | Pick(kThrows, Spec.m_Throw) |
           If(Spec.m_bOnlyOne, DamageFlag_OnlyOne) | If(Spec.m_bSparesGuard, DamageFlag_SparesGuard) |
           If(Spec.m_bNoDefence, DamageFlag_NoDefence) | If(Spec.m_bHitsAlways, DamageFlag_HitsAlways) |
           If(Spec.m_bUnknown800, DamageFlag_Unknown800);
}

DamageInfo ActionDamageObject::MakeHit(const DamageHitSpec& Spec, const AttackStrength& Strength) noexcept
{
    const auto Take = [](int32_t Value, float Rate, int32_t Least)
    { return std::max(static_cast<int32_t>(std::lround(static_cast<float>(Value) * Rate)), Least); };

    DamageInfo Hit;
    Hit.m_Kind = GetKind(Spec);
    Hit.m_Life = Take(Strength.m_Life, Spec.m_LifeRate, Spec.m_Least.m_Life);
    Hit.m_Endurance = Take(Strength.m_Endurance, Spec.m_EnduranceRate, std::max(Spec.m_Least.m_Endurance, Strength.m_LeastEndurance));
    Hit.m_Guard = Take(Strength.m_Guard, Spec.m_GuardRate, Spec.m_Least.m_Guard);
    Hit.m_ThrowForce = Spec.m_ThrowForce;
    Hit.m_Bonus = Spec.m_Bonus;
    Hit.m_Flags = GetFlags(Spec) | Strength.m_Flags | DamageFlag_InWorld;
    Hit.m_Size = Spec.m_Size;
    Hit.m_Extent = { Spec.m_Extent[0], Spec.m_Extent[1], Spec.m_Extent[2] };
    Hit.m_Ring = Spec.m_bHasRing == 1 ? Spec.m_Ring : -1.0f;
    Hit.m_pLeast = &Spec.m_Least;
    Hit.m_pSpec = &Spec;

    return Hit;
}

void ActionDamageObject::Update(const CActorModelBase& Attacker, const AttackStrength& Strength, uint32_t SharedBlow, float Seconds,
                                int32_t Number)
{
    static constexpr uint8_t kAimsAtTarget = 1;

    const DamageHitSpec& Spec = *m_pSpec;
    const float Interval = Spec.m_Interval * kSecondsPerFrame;
    const float Before = m_Time;
    m_Time += Seconds;

    if (SharedBlow != 0)
    {
        m_Blow = SharedBlow;
    }

    const bool IsNewBlow = Interval <= 0.0f || static_cast<int32_t>(m_Time / Interval) != static_cast<int32_t>(Before / Interval);

    if (m_Blow == 0 || (SharedBlow == 0 && Spec.m_bOneBlow == 0 && IsNewBlow))
    {
        m_Blow = DamageMan::GetInstance().MakeBlow(GetKind(Spec));
    }

    if (Spec.m_AimsAt != 0)
    {
        capgras::NotBuilt(0x140537470, "blows that ask first for whom the player aims at");
    }

    DamageInfo Hit = MakeHit(Spec, Strength);
    Hit.m_Number = Number;
    Hit.m_Matrix = GetActionPlace(Attacker, *m_pPlace);
    Hit.m_Attacker = Attacker.GetHandle();
    Hit.m_Reach = Spec.m_AimsAt == kAimsAtTarget ? DamageInfo::Reach::Target : DamageInfo::Reach::Near;
    Hit.m_Blow = m_Blow;
    Hit.m_Point = Hit.m_Matrix.GetColumn(tp::K_MATH::kTranslationColumn);
    Hit.m_Direction = Attacker.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
    Hit.m_Teams = Spec.m_bNoTeams != 0 ? 0 : Attacker.GetTargets();

    const auto& Angles = m_pPlace->m_Angles;

    if (!Hit.IsBall() && std::any_of(std::begin(Angles), std::end(Angles), [](float Angle) { return Angle != 0.0f; }))
    {
        capgras::NotBuilt(0x140619A00, "hits that are no balls and are turned against their owner");
    }

    DamageMan::GetInstance().Add(Hit);
}

void ActionDamageList::End(int32_t Id) noexcept
{
    std::erase_if(m_Hits, [Id](const Entry& Hit) { return Id <= 0 || Hit.m_pCommand->m_Id == Id; });
}

void ActionDamageList::EndAction(void) noexcept
{
    std::erase_if(m_Hits, [](const Entry& Hit) { return Hit.m_pCommand->m_bForState == 0; });
    m_Groups.clear();
}

void ActionDamageList::EndState(void) noexcept
{
    m_Hits.clear();
    m_Groups.clear();
}

void ActionDamageList::Update(const ActorActionBody& Attacker, float Seconds)
{
    const AttackStrength Strength = Attacker.GetAttackStrength();

    for (Entry& Hit : m_Hits)
    {
        const command::DamageHit& Command = *Hit.m_pCommand;
        const auto IsOfGroup = [&Command](const Group& Known)
        { return Known.m_Kind == Command.m_Spec.m_Kind && Known.m_Number == Command.m_Group; };
        const auto Found = std::find_if(m_Groups.begin(), m_Groups.end(), IsOfGroup);
        const bool IsKnown = Command.m_Group > 0 && Found != m_Groups.end();

        Hit.m_Object.Update(Attacker, Strength, IsKnown ? Found->m_Blow : 0, Seconds);

        if (Command.m_Group > 0 && !IsKnown)
        {
            m_Groups.push_back({ Command.m_Spec.m_Kind, Command.m_Group, Hit.m_Object.GetBlow() });
        }
    }
}

} // namespace snow
