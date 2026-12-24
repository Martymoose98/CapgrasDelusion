/** @brief Hits: what a hit does to animals and bosses, what theirs do, and what the program shows and plays of it. */
#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>

#include "capgras/Log.h"
#include "game/ActorMotion.h"
#include "game/ActorPlayable.h"
#include "game/AssetManager.h"
#include "game/CActorHasScript.h"
#include "game/CAudioMan.h"
#include "game/DamageInfo.h"
#include "game/DamageMan.h"
#include "game/GameRandom.h"
#include "game/HitBlood.h"
#include "game/MotionLoan.h"
#include "game/PlaceMath.h"
#include "game/PlayerSpec.h"
#include "game/ScriptActors.h"
#include "game/ScriptNatives.h"
#include "game/SnowEffectMan.h"
#include "libtp/math/VectorMath.h"

using namespace script_natives;
using tagscript::Value;
using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr size_t kUsualBlood = snow::EnemyBloodSetting::kUsual;
static constexpr float kWalkable = 0.7101f; // of a normal: in 0x140111D20 and 0x1401125A0 (read)

/** @brief The bits of a hit that the programs are told of. */
static constexpr uint32_t kToldFlags = 0x3FFFFFF;

/** @brief +0xC8 and +0xCC of a hit, which only the programs hear of. What they are is not known; the hits of programs have 1 for both. */
static constexpr float kUnknownOfHit = 1.0f;

static Value ToValue(int32_t Number) noexcept { return Value(static_cast<float>(Number)); }

// ---- what it is hit by ---------------------------------------------------------------------------------------------------------

/** @brief Where on the ball the hit has met: on its skin, towards the middle of the hit. */
static CVector FindTouch(const CActor& Whom, const DamageInfo& Hit, int32_t Ball) noexcept
{
    const CVector Center = Whom.GetHitBallCenter(Ball);

    return Center + tp::K_MATH::Normalize(Hit.m_Point - Center) * Whom.GetHitBallRadius(Ball);
}

/** @brief Ours: the game has no cries of pain for these three, so each dies with the loudest that it has. */
static void CryOut(const CActorHasScript& Who)
{
    static constexpr struct
    {
        std::string_view m_Model;
        uint32_t m_Sound;
    } kCries[] = { { "pig010", 72014 }, { "dog010", 72008 }, { "cat010", 72012 } };

    const std::string Model = Who.GetModelName();
    const auto Found = std::ranges::find_if(kCries, [&Model](const auto& Next) { return _stricmp(Model.c_str(), Next.m_Model.data()) == 0; });

    if (Found != std::end(kCries))
    {
        const CVector Place = Who.GetWaist();
        CAudioMan::GetInstance().PlaySe(Found->m_Sound, &Place);
    }
}

bool CActorHasScript::TakeHit(DamageInfo& Hit, DamageResult& Result, int32_t Ball)
{
    static constexpr float kThrowsDown = -1.2915437f; // radians: a throw as steep as that
    static constexpr float kDefault = 1.0f;

    const CVector Push = Hit.GetPush(*this);
    const CVector Way = Push * -1.0f;
    const CVector Touch = FindTouch(*this, Hit, Ball);
    const int32_t Who = GetWho(Find(Hit.m_Attacker));

    if (Hit.m_pSpec != nullptr)
    {
        static constexpr uint8_t kThrows = 1;
        static constexpr uint8_t kThrowsFar = 2;

        const bool Throws = Hit.m_pSpec->m_Throw == kThrows || Hit.m_pSpec->m_Throw == kThrowsFar;
        Hit.m_Flags |= Hit.m_pSpec->m_Throw == kThrows && Hit.m_pSpec->m_ThrowAngles[0] <= kThrowsDown ? DamageFlag_Unknown2000000 : 0u;
        Hit.m_Flags &= Throws ? ~0u : ~static_cast<uint32_t>(DamageFlag_HasDirection);
        m_HitBloodSet = Hit.m_pSpec->m_bBleedsWidely != 0 ? snow::EnemyBloodSetting::kWide : kUsualBlood;
    }

    if (IsLeftWithItems())
    {
        Hit.m_Flags &= ~static_cast<uint32_t>(DamageFlag_Unknown800);
    }

    m_HitBloodSize = Hit.m_pRates != nullptr ? Hit.m_pRates->m_BloodSize : kDefault;

    const Value Before[] = {
        Value(static_cast<float>(Hit.m_Flags & kToldFlags)),
        ToValue(Hit.m_Kind),
        ToValue(Ball),
        Value(GetYawTo(Way) * kDegreesPerRadian),
        Value(GetPitchTo(Way) * kDegreesPerRadian),
        Value(Touch.m_X),
        Value(Touch.m_Y),
        Value(Touch.m_Z),
        ToValue(Hit.m_Number),
        Value(kUnknownOfHit),
        Value(kUnknownOfHit),
        ToValue(Who),
    };

    // Its program may refuse the hit.
    const bool Counts = !Hears(Event::PreReceiveDamage) || Tell(Event::PreReceiveDamage, Before).GetFloat() != 0.0f;
    m_HitAngles = snow::HitBlood::DrawSprayAngles(Hit);

    if (!Counts || !CActorBodyBase::TakeHit(Hit, Result, Ball))
    {
        return false;
    }

    // Ours: whom the game lets nobody hurt bleeds, and dies by the fall of the sheep.
    if ((GetKind() & Kind_Person) != 0)
    {
        if (!m_Lender)
        {
            m_Lender = AssetManager::GetInstance().Load(AssetManager::Owner::Script, "snow/chara/sheep010");
        }

        if (Result.Has(DamageResult_Life) || Result.Has(DamageResult_Dead))
        {
            snow::HitBlood::GetInstance().OnEnemyHurt(*this, Result);
        }

        if (!IsAlive())
        {
            CryOut(*this);
            m_bLiesDead = true;
            m_bIsSolid = false;
            m_bKeepsOthersOut = false;
            m_bHasBalls = false;
        }

        return true;
    }

    // The program sees to its end itself, so it is not told that this hit was the last one: 0x14010FBA0 (read).
    const uint32_t Dead = Result.m_Flags & DamageResult_Dead;
    Result.m_Flags &= ~Dead;

    const CVector Pushed = Hit.GetPush(*this);
    const Value After[] = {
        Value(static_cast<float>(Hit.m_Flags & kToldFlags)),
        ToValue(Hit.m_Kind),
        script_natives::ToValue(m_Numbers.GetLife() > 0),
        Value(static_cast<float>(static_cast<int32_t>(Result.m_Flags))),
        ToValue(Ball),
        ToValue(Result.m_LostLife),
        ToValue(Result.m_Life),
        Before[3],
        Before[4],
        Before[5],
        Before[6],
        Before[7],
        ToValue(Hit.m_Number),
        Value(kUnknownOfHit),
        Value(kUnknownOfHit),
        Value(Hit.m_ThrowForce),
        ToValue(Hit.m_Life),
        Value(Hit.m_Bonus),
        ToValue(Who),
        script_natives::ToValue(snow::HitBlood::Bleeds(Hit)),
        Value(Pushed.m_X),
        Value(Pushed.m_Y),
        Value(Pushed.m_Z),
    };
    static_assert(std::size(After) == 23);

    const auto More = static_cast<uint32_t>(static_cast<int32_t>(Tell(Event::ReceiveDamage, After).GetFloat()));
    Result.m_Flags |= More | Dead;

    return true;
}

/** @brief The dog has a pose of its own for it, which the others do not have. */
void CActorHasScript::BeginFall(void)
{
    static constexpr const char* kOwnPose = "_01_dead^pose_01";
    static constexpr const char* kStay = "_01_stay^lo_01";
    static constexpr const char* kFalls[] = { "_dm_damage_falldown_l", "_dm_damage_falldown_r" }; // of the sheep
    static constexpr const char* kLent = "lent_fall";
    static constexpr float kPoseBlendSeconds = 0.4f;
    static constexpr float kBlendSeconds = 0.1f;

    int32_t Fall = GetMotion().Find(kOwnPose);
    const float Blend = Fall != tp::mot::MotionPackages::kNoMotion ? kPoseBlendSeconds : kBlendSeconds;

    if (Fall == tp::mot::MotionPackages::kNoMotion && m_Lender && m_Lender->IsReady())
    {
        ActorMotion Sheep;

        if (Sheep.Create(*m_Lender, 1, 1) && GetMotion().GetSkeleton() != nullptr)
        {
            const tp::mot::Cmf Theirs = Sheep.GetMotions().Get(Sheep.Find(kStay));
            const tp::mot::Cmf Own = GetMotion().GetMotions().Get(GetMotion().Find(kStay));
            const tp::mot::Cmf Motion = Sheep.GetMotions().Get(Sheep.Find(kFalls[GameRandom::Get() % std::size(kFalls)]));

            m_LentFall = LendMotion(Motion, { *Sheep.GetSkeleton(), Theirs }, { *GetMotion().GetSkeleton(), Own }, kLent);
        }

        if (!m_LentFall.empty() && GetMotion().AddMotions(tp::res::Kpk(m_LentFall)))
        {
            Fall = GetMotion().Find(kLent);
        }
    }

    if (Fall == tp::mot::MotionPackages::kNoMotion)
    {
        capgras::Log("%s has no motion for dying", GetModelName().c_str());
        return;
    }

    Play(0, Fall, false, tp::mot::MotionOrder::Start::Anew, Blend, 1.0f, 0.0f);
}

void CActorHasScript::LieDead(void)
{
    if (m_bHasFallen || (m_Lender && m_Lender->IsLoading()))
    {
        return;
    }

    m_bHasFallen = true;
    BeginFall();
    m_Lender = {};
}

void CActorHasScript::OnDeath(void)
{
    SetLife(0);
    ScriptActors::GetInstance().Forget(*this);
}

// ---- what it meets -------------------------------------------------------------------------------------------------------------

/** @brief 0x1401119F0 (read). */
void CActorHasScript::TellAboutLevel(Event Which, const CollisionHit& Hit)
{
    const float Away = tp::K_MATH::GetLength(Hit.m_Point - GetPosition());
    const Value Told[] = {
        Value(Hit.m_Normal.m_X), Value(Hit.m_Normal.m_Y), Value(Hit.m_Normal.m_Z), Value(Away),
        ToValue(Hit.m_Group),    Value(Hit.m_Point.m_X),  Value(Hit.m_Point.m_Y),  Value(Hit.m_Point.m_Z),
    };
    Tell(Which, Told);
}

void CActorHasScript::OnLanding(const CollisionHit& Floor)
{
    if (m_State.m_Kind != actor_state::Kind::Event && Floor.m_Normal.m_Y > kWalkable)
    {
        TellAboutLevel(Event::HitGround, Floor);
    }
}

void CActorHasScript::OnWall(const CollisionHit& Wall)
{
    if (m_State.m_Kind != actor_state::Kind::Event)
    {
        TellAboutLevel(Wall.m_Normal.m_Y > kWalkable ? Event::HitGround : Event::HitWall, Wall);
    }
}

void CActorHasScript::OnTouch(CActor& Other)
{
    if (m_State.m_Kind == actor_state::Kind::Event || !Hears(Event::HitObject))
    {
        return;
    }

    const CVector Way = GetPosition() - Other.GetPosition();
    const CVector Direction = tp::K_MATH::Normalize(Way);
    const CVector Velocity = Other.GetVelocity();
    const Value Told[] = {
        Value(Direction.m_X), Value(Direction.m_Y), Value(Direction.m_Z), Value(tp::K_MATH::GetLength(Way)),
        Value(Velocity.m_X),  Value(Velocity.m_Y),  Value(Velocity.m_Z),  ToValue(GetWho(&Other)),
    };
    Tell(Event::HitObject, Told);
}

void CActorHasScript::OnOwnHit(CActor& Target, const DamageResult& Result, const DamageInfo& Hit)
{
    if (m_State.m_Kind == actor_state::Kind::Event || !Hears(Event::HitAttack))
    {
        return;
    }

    const CVector Way = Hit.GetPush(*this) * -1.0f;
    const int32_t Ball = std::max(Result.m_Ball, 0);
    const CVector Touch = Target.GetHitBallCenter(Ball) + Way * Target.GetHitBallRadius(Ball);
    const Value Told[] = {
        Value(static_cast<float>(static_cast<int32_t>(Hit.m_Flags))),
        ToValue(Hit.m_Kind),
        Value(static_cast<float>(static_cast<int32_t>(Result.m_Flags))),
        Value(GetYawTo(Way) * kDegreesPerRadian),
        Value(GetPitchTo(Way) * kDegreesPerRadian),
        Value(Touch.m_X),
        Value(Touch.m_Y),
        Value(Touch.m_Z),
        ToValue(GetWho(&Target)),
        ToValue(Hit.m_Number),
    };
    Tell(Event::HitAttack, Told);
}

// ---- what its program strikes with, shows and plays ----------------------------------------------------------------------------

/** @brief 0x14012B3AF with 0x1403717B0 (read), but for two bosses that strike otherwise. For one frame. */
void CActorHasScript::MakeHit(Values Arguments) const
{
    /** @brief The places of its 29 values. */
    enum Argument : size_t
    {
        Argument_Direction = 0,
        Argument_Size = 3,
        Argument_Part = 4,
        Argument_Life = 5,
        Argument_Throw = 6,
        Argument_Bonus = 7,
        Argument_Flags = 8,
        Argument_Kind = 9,
        Argument_Reach = 10,
        Argument_Endurance = 11,
        Argument_Guard = 12,
        Argument_Teams = 13,
        Argument_Number = 14,
        Argument_Ring = 15,
        Argument_Width = 16,
        Argument_Offset = 17,
        Argument_Angles = 20,
        Argument_Extent = 23,
        Argument_Unknown800000 = 26,
    };

    const CVector Direction = GetVector(Arguments, Argument_Direction);
    const auto Kind = static_cast<size_t>(std::clamp(GetInt(Arguments, Argument_Kind), 0, static_cast<int32_t>(kBlowKinds) - 1));
    const float Ring = GetFloat(Arguments, Argument_Ring);
    const float Width = GetFloat(Arguments, Argument_Width);

    DamageInfo Hit;
    Hit.m_Size = GetFloat(Arguments, Argument_Size);

    if (Hit.m_Size <= 0.0f)
    {
        return;
    }

    Hit.m_Matrix = GetPlaceOf(*this, GetInt(Arguments, Argument_Part)) *
                   MakePlaceYxz(GetVector(Arguments, Argument_Offset), GetVector(Arguments, Argument_Angles) * kRadiansPerDegree);
    Hit.m_Point = Hit.m_Matrix.GetColumn(tp::K_MATH::kTranslationColumn);
    Hit.m_Attacker = GetHandle();
    Hit.m_Target = m_Target;
    Hit.m_Kind = static_cast<int32_t>(Kind);
    Hit.m_Reach = static_cast<DamageInfo::Reach>(GetInt(Arguments, Argument_Reach));
    Hit.m_Blow = m_Blows[Kind];
    Hit.m_Life = GetInt(Arguments, Argument_Life);
    Hit.m_Endurance = GetInt(Arguments, Argument_Endurance);
    Hit.m_Guard = GetInt(Arguments, Argument_Guard);
    Hit.m_ThrowForce = GetFloat(Arguments, Argument_Throw);
    Hit.m_Bonus = GetFloat(Arguments, Argument_Bonus);
    Hit.m_Direction =
        tp::K_MATH::HasLength(Direction) ? tp::K_MATH::Normalize(Direction) : GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
    Hit.m_Flags = static_cast<uint32_t>(GetInt(Arguments, Argument_Flags)) | DamageFlag_HasDirection | DamageFlag_InWorld |
                  (GetFloat(Arguments, Argument_Unknown800000) != 0.0f ? DamageFlag_Unknown800000 : 0u);
    Hit.m_Teams = static_cast<uint32_t>(GetInt(Arguments, Argument_Teams));
    Hit.m_Extent = Width > 0.0f ? CVector{ 1.0f, Width / Hit.m_Size, 1.0f } : GetVector(Arguments, Argument_Extent);
    Hit.m_Ring = Ring < 0.0f ? Hit.m_Size : Ring;
    Hit.m_Number = GetInt(Arguments, Argument_Number);

    DamageMan::GetInstance().Add(Hit);
}

/** @brief The number of the effect, its place, its angles in degrees and its size. 0x14011DEDD (read). */
void CActorHasScript::MakeEffect(Values Arguments) const
{
    static constexpr size_t kPlace = 1;
    static constexpr size_t kAngles = 4;
    static constexpr size_t kSize = 7;
    static constexpr int32_t kSprayEffect = 150;
    static constexpr char kWideSprayEffect[] = "efC_hitBlood06"; // 0x140AE2E80

    const int32_t Number = GetInt(Arguments, 0);

    if (Number < 0)
    {
        return;
    }

    SnowEffectMan& Effects = SnowEffectMan::GetInstance();
    const float Size = GetFloat(Arguments, kSize);
    const CMatrix Place = MakePlaceYxz(GetVector(Arguments, kPlace), GetVector(Arguments, kAngles) * kRadiansPerDegree);
    const bool IsWide = Number == kSprayEffect && m_HitBloodSet != kUsualBlood;
    const tp::effect_lib::CEffectHandle New =
        IsWide ? Effects.Create(kWideSprayEffect, Place) : Effects.CreateByNumber(static_cast<uint32_t>(Number), Place);

    if (tp::effect_lib::CEffect* const pEffect = Effects.Find(New))
    {
        pEffect->SetScale({ Size, Size, Size, Size });
    }
}

bool CActorHasScript::CallHitNative(int32_t Number, Values Arguments)
{
    static constexpr size_t kPlace = 1;
    static constexpr size_t kAngles = 4;
    static constexpr size_t kDelay = 7;

    const int32_t Index = GetInt(Arguments, 0);

    switch (static_cast<HitNative>(Number))
    {
    case HitNative::BeginBlow:
        if (Index >= 0 && static_cast<size_t>(Index) < kBlowKinds)
        {
            m_Blows[static_cast<size_t>(Index)] = DamageMan::GetInstance().MakeBlow(Index);
        }
        return true;

    case HitNative::MakeHit: MakeHit(Arguments); return true;
    case HitNative::GetHitAngle: Push(Value(GetAxis(m_HitAngles, Index) * kDegreesPerRadian)); return true;
    case HitNative::MakeEffect: MakeEffect(Arguments); return true;

    case HitNative::StainGround:
    {
        const CMatrix Place = MakePlaceYxz(GetVector(Arguments, kPlace), GetVector(Arguments, kAngles) * kRadiansPerDegree);
        snow::HitBlood::GetInstance().StainFor(*this, Index, Place, GetFloat(Arguments, kDelay));
        return true;
    }

    // How large the blood of this kind spurts, times that of the hit.
    case HitNative::GetBloodSize:
    {
        const snow::EnemyBloodSetting::Set* const pSet = snow::HitBlood::GetInstance().FindSet(*this, m_HitBloodSet);
        const float Size = pSet != nullptr ? GameRandom::GetFloat(pSet->m_SpraySize.m_Least, pSet->m_SpraySize.m_Most) : 1.0f;
        Push(Value(Size * m_HitBloodSize));
        return true;
    }

    // And how high over the place of the hit.
    case HitNative::GetBloodHeight:
    {
        const snow::EnemyBloodSetting::Set* const pSet = snow::HitBlood::GetInstance().FindSet(*this, kUsualBlood);
        Push(Value(pSet != nullptr && pSet->m_OffsetCount > 0 ? pSet->m_Offsets.Get()[0].m_Up : 0.0f));
        return true;
    }

    case HitNative::PlaySound:
    {
        static constexpr size_t kVolume = 4;

        const CVector Place = GetVector(Arguments, kPlace);

        if (Index >= 0)
        {
            CAudioMan::GetInstance().PlaySe(static_cast<uint32_t>(Index), &Place, GetFloat(Arguments, kVolume));
        }
        return true;
    }

    default: return false;
    }
}
