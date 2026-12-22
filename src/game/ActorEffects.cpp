#include "game/ActorEffects.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>

#include "capgras/Log.h"
#include "game/CActorModelBase.h"
#include "game/CollisionWorld.h"
#include "game/GroundMaterials.h"
#include "game/SnowEffectMan.h"

namespace snow
{

using tp::effect_lib::CEffect;
using tp::effect_lib::CEffectHandle;
using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;

static CVector ToVector(const float (&Numbers)[3]) noexcept { return { Numbers[0], Numbers[1], Numbers[2] }; }

static CVector CrossProduct(const CVector& Left, const CVector& Right) noexcept
{
    return { Left.m_Y * Right.m_Z - Left.m_Z * Right.m_Y, Left.m_Z * Right.m_X - Left.m_X * Right.m_Z,
             Left.m_X * Right.m_Y - Left.m_Y * Right.m_X };
}

CMatrix StandOn(const CVector& Normal, const CVector& Forward) noexcept
{
    static constexpr CVector kNoLeft = { 0.0f, 1.0f, 0.0f }; // retail's, when it looks along the normal
    static constexpr CVector kNoSecondLeft = { 1.0f, 0.0f, 0.0f };

    const CVector Side = CrossProduct(tp::K_MATH::GetDirection(Normal), tp::K_MATH::GetDirection(Forward));
    const CVector Left = tp::K_MATH::GetLength(Side) > 0.0f ? tp::K_MATH::GetDirection(Side) : kNoLeft;
    const CVector Ahead = tp::K_MATH::GetDirection(CrossProduct(Left, Normal));
    const CVector SecondSide = CrossProduct(tp::K_MATH::GetDirection(Normal), Ahead);
    const CVector SecondLeft = tp::K_MATH::GetLength(SecondSide) > 0.0f ? tp::K_MATH::GetDirection(SecondSide) : kNoSecondLeft;

    CMatrix Turn;
    Turn.SetColumn(tp::K_MATH::kLeftColumn, SecondLeft);
    Turn.SetColumn(tp::K_MATH::kUpColumn, CrossProduct(Ahead, SecondLeft));
    Turn.SetColumn(tp::K_MATH::kForwardColumn, Ahead);

    return Turn;
}

/** @brief A turn without some of its three angles. In 0x140619A00, with 0x1406DBD30 and 0x1406DB8C0 (read). */
static CMatrix DropAngles(const CMatrix& Turn, const EffectPlace& Place) noexcept
{
    static constexpr float kSteep = 0.999f;

    const CVector Ahead = Turn.GetColumn(tp::K_MATH::kForwardColumn);
    CMatrix Rest;

    if (Place.m_bDropsRoll == 0)
    {
        // Retail takes a part of the quaternion for the angle; kept.
        Rest = Rest * tp::K_MATH::MakeRotationZ(tp::K_MATH::GetRotation(Turn).m_Z);
    }

    if (Place.m_bDropsYaw == 0 && std::abs(tp::K_MATH::GetDirection(Ahead).m_Y) <= kSteep)
    {
        Rest = Rest * tp::K_MATH::MakeRotationY(std::atan2(Ahead.m_X, Ahead.m_Z));
    }

    if (Place.m_bDropsPitch == 0)
    {
        Rest = Rest * tp::K_MATH::MakeRotationX(std::atan2(-Ahead.m_Y, std::hypot(Ahead.m_X, Ahead.m_Z)));
    }

    return Rest;
}

CMatrix ActorEffects::GetBase(EffectPlace::Base Base, const char* Bone) const noexcept
{
    switch (Base)
    {
    case EffectPlace::Base::Waist:
        return m_Actor.GetWaistMatrix();

    case EffectPlace::Base::NamedBone:
        return m_Actor.GetBonePlace(Bone != nullptr ? m_Actor.FindBone(Bone) : tp::mot::Cjf::kNoBone);

    case EffectPlace::Base::Part:
        capgras::NotBuilt(0x140154630, "effects at a part of an actor that has a number");

        return m_Actor.GetMatrix();

    default:
        return m_Actor.GetMatrix();
    }
}

void ActorEffects::Move(Follower& Which) const
{
    const EffectPlace& Place = *Which.m_pPlace;
    CollisionWorld& World = CollisionWorld::GetInstance();
    CVector Point = Which.m_Matrix.GetColumn(tp::K_MATH::kTranslationColumn);

    if (Place.m_bStays == 0 || !Which.m_bIsPlaced)
    {
        CMatrix Base = GetBase(Place.m_Base, Place.m_Bone.Get());
        CVector Origin = Base.GetColumn(tp::K_MATH::kTranslationColumn);

        if (Place.m_bOnFloor != 0)
        {
            const CollisionHit Floor = World.CheckFloor(Origin, Place.m_FloorAbove, Place.m_FloorDepth);

            if (Floor.m_bHit)
            {
                const GroundSettings& Ground = GroundMaterials::GetInstance().GetSettings();
                const bool IsWater = Floor.m_Material == static_cast<int32_t>(GroundMaterial::Water);
                Origin = Floor.m_Point;

                if (Place.m_bOnWater != 0 && IsWater && !Ground.m_bIgnoresWater)
                {
                    Origin.m_Y = Ground.m_WaterHeight;
                }

                Which.m_LastFloor = Origin;
            }
            else if (Place.m_bLeavesFloor == 0 && Which.m_LastFloor)
            {
                Origin.m_Y = Which.m_LastFloor->m_Y;
            }
        }

        Base.SetColumn(tp::K_MATH::kTranslationColumn, Origin);
        Point = tp::K_MATH::Transform(Base, ToVector(Place.m_Offset) + Which.m_MoreOffset);
    }

    if (Place.m_bKeepsTurn == 0 || !Which.m_bIsPlaced)
    {
        CMatrix Turn = GetBase(Place.m_TurnBase, Place.m_TurnBone.Get());
        Turn.SetColumn(tp::K_MATH::kTranslationColumn, {});

        if (Place.m_bTurnsToFloor != 0)
        {
            if (const CollisionHit Floor = World.CheckFloor(Point, Place.m_TurnFloorAbove, Place.m_TurnFloorDepth); Floor.m_bHit)
            {
                Turn = StandOn(Floor.m_Normal, Turn.GetColumn(tp::K_MATH::kForwardColumn));
            }
        }

        if (Place.m_bDropsPitch != 0 || Place.m_bDropsYaw != 0 || Place.m_bDropsRoll != 0)
        {
            Turn = DropAngles(Turn, Place);
        }

        const CVector Angles = ToVector(Place.m_Angles) * kRadiansPerDegree;
        Which.m_Matrix = Turn * tp::K_MATH::MakeTransform({}, tp::K_MATH::MakeRotation(Angles), 1.0f);
    }

    Which.m_Matrix.SetColumn(tp::K_MATH::kTranslationColumn, Point);
    Which.m_bIsPlaced = true;
}

ActorEffects::Follower ActorEffects::Follow(const EffectPlace& Place) const
{
    Follower New;
    New.m_pPlace = &Place;

    if (const CVector More = ToVector(Place.m_OffsetBySize); (m_Actor.GetKind() & CActor::Kind_Player) != 0 && !(More == CVector()))
    {
        New.m_MoreOffset = More * m_Actor.GetWeaponEffectSize();
    }

    Move(New);

    return New;
}

CMatrix ActorEffects::FindPlace(const EffectPlace& Place) const { return Follow(Place).m_Matrix; }

CEffect* ActorEffects::Create(const EffectLook& Look, const CMatrix& Place)
{
    static constexpr float kGamma = 2.2f;

    SnowEffectMan& Effects = SnowEffectMan::GetInstance();
    const char* const pName = Look.m_Name.Get();
    CEffect* const pEffect = pName != nullptr && *pName != '\0' ? Effects.Find(Effects.Create(pName, Place)) : nullptr;

    if (pEffect != nullptr)
    {
        pEffect->SetSpeed(Look.m_Speed);
        pEffect->SetColor({ std::pow(Look.m_Color[0], kGamma), std::pow(Look.m_Color[1], kGamma), std::pow(Look.m_Color[2], kGamma),
                            Look.m_Color[3] });
    }

    if (Look.m_Unknown38 > 0.0f)
    {
        capgras::NotBuilt(0x1401532D0, "an effect with which something of its actor begins anew");
    }

    return pEffect;
}

CEffectHandle ActorEffects::Start(const EffectLook& Look, const EffectPlace& Place)
{
    if (Look.m_bNotOnClass31 != 0)
    {
        capgras::NotBuilt(0x1406A6310, "whom a finishing blow strikes (snow::StateActionCriticalAttack +0xF0): one kind does not bleed");
    }

    if (Look.m_bByBlow != 0)
    {
        capgras::NotBuilt(0x1406BAE90, "effects that go as fast as the player strikes");
    }

    Follower New = Follow(Place);
    CEffect* const pEffect = Create(Look, New.m_Matrix);

    if (pEffect == nullptr)
    {
        return {};
    }

    // 0x140151E10.
    const CVector& ModelSize = m_Actor.GetModelScale();
    const float ModelSizes[3] = { ModelSize.m_X, ModelSize.m_Y, ModelSize.m_Z };
    float Size[3];

    for (size_t Axis = 0; Axis < std::size(Size); ++Axis)
    {
        const bool IsByWeapon = Look.m_bByWeapon != 0 && Look.m_bKeepsSize[Axis] == 0;
        const float OfWeapon = IsByWeapon ? m_Actor.GetWeaponEffectSize() * Look.m_SizeByWeapon[Axis] : 1.0f;
        const float OfModel = Look.m_bNotByModel == 0 ? ModelSizes[Axis] : 1.0f;
        Size[Axis] = Look.m_Size[Axis] * OfWeapon * OfModel;
    }

    pEffect->SetScale({ Size[0], Size[1], Size[2], 1.0f });
    New.m_Effect = pEffect->GetHandle();
    m_Followers.push_back(New);

    return New.m_Effect;
}

CEffectHandle ActorEffects::StartAt(const EffectLook& Look, const CMatrix& Place)
{
    CEffect* const pEffect = Create(Look, Place);

    if (pEffect == nullptr)
    {
        return {};
    }

    pEffect->SetScale({ Look.m_Size[0], Look.m_Size[1], Look.m_Size[2], 1.0f });

    Follower New;
    New.m_Effect = pEffect->GetHandle();
    m_Followers.push_back(New);

    return New.m_Effect;
}

void ActorEffects::Update(void)
{
    SnowEffectMan& Effects = SnowEffectMan::GetInstance();
    std::erase_if(m_Followers, [&Effects](const Follower& Which) { return !Effects.IsPlaying(Which.m_Effect); });

    for (Follower& Which : m_Followers)
    {
        if (Which.m_pPlace != nullptr)
        {
            Move(Which);
            Effects.Find(Which.m_Effect)->SetTransform(Which.m_Matrix);
        }
    }
}

void ActorEffects::StopAll(void) noexcept
{
    for (const Follower& Which : m_Followers)
    {
        SnowEffectMan::GetInstance().Stop(Which.m_Effect, false);
    }

    m_Followers.clear();
}

} // namespace snow
