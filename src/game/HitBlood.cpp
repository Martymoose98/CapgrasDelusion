#include "game/HitBlood.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iterator>
#include <numbers>
#include <string>

#include "capgras/Log.h"
#include "game/ActorActionBody.h"
#include "game/AppDecalManager.h"
#include "game/AssetManager.h"
#include "game/CActorVehicle.h"
#include "game/CollisionWorld.h"
#include "game/DamageInfo.h"
#include "game/GameRandom.h"
#include "game/PlaceMath.h"
#include "game/PlayerSpec.h"
#include "game/SnowEffectMan.h"
#include "libtp/fnd/Hash.h"
#include "libtp/math/VectorMath.h"
#include "libtp/xon/ResXon.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

namespace snow
{

using Range = EnemyBloodSetting::Range;

static constexpr CVector kUp = { 0.0f, 1.0f, 0.0f };
static constexpr CVector kOverGround = { 0.0f, 0.01f, 0.0f }; // 0x140AE9FE0
static constexpr float kPi = std::numbers::pi_v<float>;

// Effects by their numbers, 0x140196CA0 (read): 6, 10 to 13 there.
static constexpr uint32_t kBlowEffect = 148;
static constexpr uint32_t kSprayEffect = 150;
static constexpr uint32_t kDeadlySprayEffect = 149;
static constexpr uint32_t kOtherDeadlySprayEffect = 252;
static constexpr uint32_t kStainEffect = 213;
static constexpr char kWideSprayEffect[] = "efC_hitBlood06"; // 0x140198150

static float Draw(const Range& Which) noexcept { return GameRandom::GetFloat(Which.m_Least, Which.m_Most); }

/** @brief From Least to Most, both of them included. */
static int32_t DrawCount(const int32_t (&Which)[2]) noexcept { return Which[0] + GameRandom::Get() % std::max(Which[1] - Which[0] + 1, 1); }

static void SetSize(tp::effect_lib::CEffectHandle Which, float Size) noexcept
{
    if (tp::effect_lib::CEffect* const pEffect = SnowEffectMan::GetInstance().Find(Which))
    {
        pEffect->SetScale({ Size, Size, Size, Size });
    }
}

HitBlood& HitBlood::GetInstance(void)
{
    static HitBlood s_Instance;

    return s_Instance;
}

void HitBlood::LoadFiles(void)
{
    if (!m_Settings)
    {
        AssetManager& Assets = AssetManager::GetInstance();
        m_Settings = Assets.Load(AssetManager::Owner::Always, "param/enemy/snow_enemy_blood_offset");
        m_Decals = Assets.Load(AssetManager::Owner::Always, "param/xon/actor_decal_setting");
    }
}

void HitBlood::Finalize(void) noexcept
{
    Clear();
    m_Settings.Reset();
    m_Decals.Reset();
}

template <typename T>
const T* HitBlood::GetTable(const tp::fnd::SharedHandle<tp::res::ResourcePack>& Pack, const char* FileName)
{
    const auto* const pFile =
        Pack && Pack->IsReady() ? dynamic_cast<const tp::xon::ResXon*>(Pack->Find(tp::fnd::HashTextPtr(FileName))) : nullptr;

    return pFile != nullptr ? pFile->GetPayload<T>() : nullptr;
}

/** @brief 0x140185130 (read). */
const EnemyBloodSetting* HitBlood::FindSetting(const CActorModelBase& Who) const { return FindSetting(Who.GetModelName()); }

const EnemyBloodSetting* HitBlood::FindSetting(std::string Name) const
{
    const auto* const pTable = GetTable<EnemyBloodSettingPackage>(m_Settings, "snow_enemy_blood_offset.bxon");

    if (pTable == nullptr)
    {
        return nullptr;
    }

    const EnemyBloodSetting* const pFirst = pTable->m_Settings.Get();
    // "mml011", and there "MML011"
    std::ranges::transform(Name, Name.begin(), [](char Letter) { return static_cast<char>(std::toupper(static_cast<uint8_t>(Letter))); });
    const uint32_t Model = tp::fnd::HashText(Name.c_str());
    const auto* const pFound = std::find_if(pFirst, pFirst + pTable->m_Count,
                                            [Model](const EnemyBloodSetting& Next) { return Next.m_Model.m_Hash == Model; });

    return pFound != pFirst + pTable->m_Count ? pFound : nullptr;
}

const EnemyBloodSetting::Set* HitBlood::FindSet(const CActorModelBase& Who, size_t Set) const
{
    const EnemyBloodSetting* const pSetting = Set < EnemyBloodSetting::kSets ? FindSetting(Who) : nullptr;

    return pSetting != nullptr ? &pSetting->m_Sets[Set] : nullptr;
}

/** @brief One of a list, or -1. 0x140186070 (read). */
static int32_t DrawKind(const ActorDecalSettingPackage::Kinds& From) noexcept
{
    return From.m_Count > 0 ? From.m_Kinds.Get()[GameRandom::Get() % From.m_Count] : -1;
}

/** @brief 0x140196C30 (read). */
int32_t HitBlood::DrawGroundKind(void) const
{
    const auto* const pTable = GetTable<ActorDecalSettingPackage>(m_Decals, "actor_decal_setting.bxon");

    return pTable != nullptr ? DrawKind(pTable->m_Ground) : -1;
}

void HitBlood::StainFor(const CActorModelBase& Who, int32_t Which, const CMatrix& Place, float Delay) const
{
    const auto* const pTable = GetTable<ActorDecalSettingPackage>(m_Decals, "actor_decal_setting.bxon");

    if (pTable == nullptr)
    {
        return;
    }

    // The programs' numbers for the ground and the other lists.
    const ActorDecalSettingPackage::Kinds* const kLists[] = { &pTable->m_Others[0], &pTable->m_Ground, &pTable->m_Others[0],
                                                              &pTable->m_Others[4], &pTable->m_Others[1] };
    const int32_t Kind = Which >= 0 && static_cast<size_t>(Which) < std::size(kLists) ? DrawKind(*kLists[Which]) : -1;

    if (Kind < 0)
    {
        return;
    }

    const EnemyBloodSetting::Set* const pSet = FindSet(Who, EnemyBloodSetting::kUsual);
    const float Size = pSet != nullptr ? Draw(pSet->m_StainSize) : 1.0f;
    AppDecalManager::GetInstance().Create(Kind, Place, Delay, AppDecalManager::Option_None, Size);
}

CVector HitBlood::DrawSprayAngles(const DamageInfo& Hit) noexcept
{
    CVector Angles;

    if (Hit.m_pSpec != nullptr)
    {
        const float(&Middle)[3] = Hit.m_pSpec->m_BloodAngles;
        const float(&Spread)[3] = Hit.m_pSpec->m_BloodAngleSpread;

        // In the order of 0x140185490: z, y, x.
        Angles.m_Z = Middle[2] + GameRandom::GetFloat(-Spread[2], Spread[2]);
        Angles.m_Y = Middle[1] + GameRandom::GetFloat(-Spread[1], Spread[1]);
        Angles.m_X = Middle[0] + GameRandom::GetFloat(-Spread[0], Spread[0]);
    }

    return Angles;
}

bool HitBlood::Bleeds(const DamageInfo& Hit) noexcept
{
    static constexpr int32_t kFirstDry = 6; // of the numbers of blows
    static constexpr int32_t kLastDry = 8;

    if (Hit.m_pSpec != nullptr)
    {
        return Hit.m_pSpec->m_bBleeds != 0;
    }

    return !Hit.Has(DamageFlag_Magic_maybe) && (Hit.m_Number < kFirstDry || Hit.m_Number > kLastDry);
}

float HitBlood::DrawStainAngle(float Swing) noexcept
{
    static constexpr float kRadians = kPi / 180.0f;
    static constexpr float kNearest = 20.0f * kRadians;
    static constexpr float kFurthest = 90.0f * kRadians;

    const float Side = std::remainder(Swing, 2.0f * kPi);

    if (Side == 0.0f)
    {
        return GameRandom::GetFloat(-kNearest, kNearest);
    }

    return std::copysign(GameRandom::GetFloat(kNearest, kFurthest), Side);
}

/**
 * @brief Where the blow has met, looking to where it came from. 0x140197370 (read) for the balls. Retail takes the way of the blow itself,
 * which it keeps with the result (+0x9C); ours does not have that and takes the way in which the hit pushes.
 */
static CMatrix GetWound(const CActorBodyBase& Who, const DamageResult& Result, const CVector& Out) noexcept
{
    if (Result.HasMetBody())
    {
        return LookAlong(Out, kUp, Result.m_Touch.m_Point);
    }

    const int32_t Ball = Result.m_Ball;
    const bool IsThere = Ball >= 0 && Ball < Who.GetHitBallCount();
    const CVector Center = IsThere ? Who.GetHitBallCenter(Ball) : Who.GetWaist();

    return LookAlong(Out, kUp, Center + Out * Who.GetHitBallRadius(std::max(Ball, 0)));
}

/** @brief From where the blood spurts, and to where: away from the blow, turned as the blade was. */
static CMatrix GetSpray(const CActorBodyBase& Who, const CMatrix& Wound, const DamageInfo& Hit, const EnemyBloodSetting::Set& Usual)
{
    static constexpr float kNearest = 0.3f; // 0x140ACE430
    static constexpr float kFurthest = 0.8f;
    static constexpr int32_t kLying = 1; // of the offsets

    const CVector Out = Wound.GetColumn(tp::K_MATH::kForwardColumn);
    const CVector Waist = Who.GetWaist();
    const float Radius = Who.GetHitBallRadius(0);
    const auto* const pVehicle = dynamic_cast<const CActorVehicle*>(&Who);
    const bool Lies = pVehicle != nullptr && pVehicle->IsDown() && Usual.m_OffsetCount > kLying;
    CVector Way = Wound.GetColumn(tp::K_MATH::kTranslationColumn) + Out * (GameRandom::GetFloat(kNearest, kFurthest) * Radius) - Waist;

    if (Usual.m_OffsetCount > 0)
    {
        const EnemyBloodSetting::Offset& Offset = Usual.m_Offsets.Get()[Lies ? kLying : 0];
        Way = tp::K_MATH::Normalize(Way) * Offset.m_Out + kUp * Offset.m_Up;
    }

    const CMatrix Turn = tp::K_MATH::MakeTransform({}, tp::K_MATH::MakeRotation(HitBlood::DrawSprayAngles(Hit)), 1.0f);
    CMatrix Spray = tp::K_MATH::MakeRotationY(kPi) * LookAlong(Out, kUp, {}) * Turn;
    Spray.SetColumn(tp::K_MATH::kTranslationColumn, (Lies ? Who.GetPosition() : Waist) + Way);

    return Spray;
}

/** @brief The three with the spears never bleed. In 0x1401920A0 (read). */
static bool IsAllArmour(const CActorBodyBase& Who) noexcept
{
    static constexpr int32_t kFirst = 41;
    static constexpr int32_t kLast = 43;

    return Who.GetClassNumber() >= kFirst && Who.GetClassNumber() <= kLast;
}

/** @brief For a model that is not in the table: what 0x1401920A0 (read) begins with. */
static void SetDefault(const CActorBodyBase& Who, EnemyBloodSetting::Set& Set) noexcept
{
    static constexpr Range kStainSize = { 0.8f, 1.2f };
    static constexpr Range kStainRadius = { 1.2f, 2.0f }; // times that of the ball for hits
    static constexpr float kLarge = 1.5f;

    const auto* const pVehicle = dynamic_cast<const CActorVehicle*>(&Who);
    const float Size = pVehicle != nullptr && pVehicle->GetBulk() == CActorVehicle::Bulk::Large ? kLarge : 1.0f;
    const float Radius = Who.GetHitBallRadius(0);

    Set.m_StainSize = { kStainSize.m_Least * Size, kStainSize.m_Most * Size };
    Set.m_SpraySize = { 1.0f, 1.0f };
    Set.m_StainRadius = { kStainRadius.m_Least * Radius, kStainRadius.m_Most * Radius };
    Set.m_StainCount[0] = 1;
    Set.m_StainCount[1] = 1;
}

void HitBlood::OnEnemyHurt(const CActorBodyBase& Who, const DamageResult& Result)
{
    static constexpr int32_t kFirstOther = 3; // two numbers of blows whose deadly spray is another one
    static constexpr int32_t kLastOther = 4;

    if (Result.m_pHit == nullptr)
    {
        return;
    }

    SnowEffectMan& Effects = SnowEffectMan::GetInstance();
    const DamageInfo& Hit = *Result.m_pHit;
    const CVector Push = Hit.GetPush(Who);
    const CVector Out = tp::K_MATH::HasLength(Push) ? Push * -1.0f : Who.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
    const CMatrix Wound = GetWound(Who, Result, Out);

    if (!Hit.Has(DamageFlag_Magic_maybe))
    {
        Effects.CreateByNumber(kBlowEffect, Wound);
    }

    if (!Bleeds(Hit) || IsAllArmour(Who))
    {
        return;
    }

    // Ours: people, dogs, pigs and cats are in no table, since the game never lets them be hurt. They bleed like the small shade.
    const EnemyBloodSetting* const pOwn = FindSetting(Who);
    const EnemyBloodSetting* const pSetting = pOwn == nullptr && (Who.GetKind() & CActor::Kind_Person) != 0 ? FindSetting("MML011") : pOwn;

    EnemyBloodSetting::Set Default = {}; // it finds its offsets by where it is, so it cannot be copied
    SetDefault(Who, Default);
    const EnemyBloodSetting::Set& Usual = pSetting != nullptr ? pSetting->m_Sets[EnemyBloodSetting::kUsual] : Default;
    const auto DrawSpraySize = [pSetting](size_t Which) { return pSetting != nullptr ? Draw(pSetting->m_Sets[Which].m_SpraySize) : 1.0f; };
    const bool IsWide = Hit.m_pSpec != nullptr && Hit.m_pSpec->m_bBleedsWidely == 1;
    const float Rate = Hit.m_pRates != nullptr ? Hit.m_pRates->m_BloodSize : 1.0f;
    const CMatrix Spray = GetSpray(Who, Wound, Hit, Usual);
    const auto Handle = IsWide ? Effects.Create(kWideSprayEffect, Spray) : Effects.CreateByNumber(kSprayEffect, Spray);
    SetSize(Handle, DrawSpraySize(IsWide ? EnemyBloodSetting::kWide : EnemyBloodSetting::kUsual) * Rate);

    if (tp::effect_lib::CEffect* const pEffect = Effects.Find(Handle))
    {
        pEffect->SetSpeed(GetTable<EnemyBloodSettingPackage>(m_Settings, "snow_enemy_blood_offset.bxon")->m_SpraySpeed);
    }

    if (!Who.IsAlive())
    {
        // One of the two numbers stands upright, and turns with the blow.
        const CVector From = Spray.GetColumn(tp::K_MATH::kTranslationColumn);
        const CVector Along = Out * -1.0f;
        const bool IsOther = Hit.m_Number >= kFirstOther && Hit.m_Number <= kLastOther;
        const CMatrix Place = Hit.m_Number == kLastOther ? LookAlong(kUp, Along, From) : LookAlong(Along, kUp, From);
        SetSize(Effects.CreateByNumber(IsOther ? kOtherDeadlySprayEffect : kDeadlySprayEffect, Place),
                DrawSpraySize(EnemyBloodSetting::kDeadly));
    }

    StainGround(Who, Result, Usual);
}

/** @brief Both of a pair that an action gives, or those of the table. 0x14019DBE0 and 0x14019DC10 (read). */
static Range Choose(const float (&Given)[2], const Range& Own) noexcept
{
    return Given[0] >= 0.0f && Given[1] >= 0.0f ? Range{ Given[0], Given[1] } : Own;
}

void HitBlood::StainGround(const CActorBodyBase& Who, const DamageResult& Result, const EnemyBloodSetting::Set& Usual) const
{
    static constexpr float kDepth = 4.0f; // 0x140D4F0A8, how far below the waist the ground is looked for
    static constexpr float kDepthOfLarge = 8.0f;
    static constexpr float kDelay = 0.17f; // until a stain is there
    static constexpr float kLongestDelayOfDead = 0.4f; // 0x140AD78AC

    const DamageInfo& Hit = *Result.m_pHit;
    const CActor* const pAttacker = CActor::Find(Hit.m_Attacker);
    auto* const pStriker = dynamic_cast<ActorActionBody*>(CActor::Find(Result.m_Attacker));
    GroundBloodWish* const pWish = pStriker != nullptr ? &pStriker->GetGroundBlood() : nullptr;
    const command::ReserveGroundBlood* const pGiven = pWish != nullptr ? pWish->GetCommand() : nullptr;

    const bool HasCount = pGiven != nullptr && pGiven->m_Count[0] >= 0 && pGiven->m_Count[1] >= 0;
    const Range Radii = pGiven != nullptr ? Choose(pGiven->m_Radius, Usual.m_StainRadius) : Usual.m_StainRadius;
    const Range Sizes = pGiven != nullptr ? Choose(pGiven->m_Size, Usual.m_StainSize) : Usual.m_StainSize;
    const bool IsAimed = pAttacker != nullptr && Hit.m_pSpec != nullptr && (pGiven == nullptr || pGiven->m_bAround == 0);
    const CVector Waist = Who.GetWaist();
    const int32_t Count = DrawCount(HasCount ? pGiven->m_Count : Usual.m_StainCount);
    const auto* const pVehicle = dynamic_cast<const CActorVehicle*>(&Who);
    const bool IsLarge = pVehicle != nullptr && pVehicle->GetBulk() == CActorVehicle::Bulk::Large;

    for (int32_t Index = 0; Index < Count && (pWish == nullptr || pWish->HasLeft()); ++Index)
    {
        const float Radius = Draw(Radii);
        CVector Point = Waist;

        if (IsAimed)
        {
            const CVector Way = tp::K_MATH::Normalize(pAttacker->GetWaist() - Waist);
            const CMatrix Turn = tp::K_MATH::MakeRotationY(DrawStainAngle(Hit.m_pSpec->m_SoftEffect.m_Angles[2]));
            Point = Point + tp::K_MATH::Transform(Turn, Way) * Radius;
        }
        else
        {
            Point.m_X += GameRandom::GetFloat(-Radius, Radius);
            Point.m_Z += GameRandom::GetFloat(-Radius, Radius);
        }

        const float Depth = IsLarge ? kDepthOfLarge : kDepth;
        const CollisionHit Ground = CollisionWorld::GetInstance().CheckFloor(Point, 0.0f, Depth);

        // Not on what moves.
        if (!Ground.m_bHit || CActor::Find({ Ground.m_Owner.m_Index, Ground.m_Owner.m_Serial }) != nullptr)
        {
            continue;
        }

        const CMatrix Place = StandAt(Ground.m_Normal, Ground.m_Point + kOverGround);
        const float Delay = Who.IsAlive() ? kDelay : GameRandom::GetFloat(0.0f, kLongestDelayOfDead);
        const float Size = Draw(Sizes);

        if (AppDecalManager::GetInstance().Create(DrawGroundKind(), Place, Delay, AppDecalManager::Option_None, Size) != 0 &&
            pWish != nullptr)
        {
            pWish->CountOne();
        }

        SetSize(SnowEffectMan::GetInstance().CreateByNumber(kStainEffect, Place), Size);
    }
}

int32_t HitBlood::DrawStainCount(const DamageInfo& Hit) noexcept
{
    static constexpr float kPercent = 100.0f;
    static constexpr float kChanceOfMiddle = 60.0f; // 0x140D4F0B4
    static constexpr float kChanceOfLight = 30.0f;
    static constexpr int32_t kOfHeavy[2] = { 3, 5 };
    static constexpr int32_t kOfMiddle[2] = { 2, 4 };
    static constexpr int32_t kOfLight[2] = { 2, 3 };

    if (Hit.Has(DamageFlag_Heavy))
    {
        return DrawCount(kOfHeavy);
    }

    const bool IsMiddle = Hit.Has(DamageFlag_Middle);

    if (GameRandom::GetShare() * kPercent > (IsMiddle ? kChanceOfMiddle : kChanceOfLight))
    {
        return 0;
    }

    return DrawCount(IsMiddle ? kOfMiddle : kOfLight);
}

void HitBlood::StainRoundFeet(const CActor& Who, const int32_t (&Kinds)[2], int32_t Count, float StepSeconds)
{
    static constexpr float kSteepest = 0.02f; // of the normal's y
    static constexpr float kWidthOfEach = 0.2f;
    static constexpr float kWidest = 1.4f;
    static constexpr float kEffectSize = 0.7f; // 0x140B221C0
    static constexpr Range kSizes = { 0.4f, 0.6f };

    const CollisionHit& Floor = Who.GetFloor();

    if (!Floor.m_bHit || std::fabs(Floor.m_Normal.m_Y) < kSteepest)
    {
        return;
    }

    const CMatrix Middle = StandAt(Floor.m_Normal, Floor.m_Point + kOverGround);
    const float Width = std::min(kWidest, static_cast<float>(Count) * kWidthOfEach);

    for (int32_t Index = 0; Index < Count; ++Index)
    {
        const float Aside = GameRandom::GetFloat(-Width, Width);
        const float Ahead = GameRandom::GetFloat(-Width, Width);
        const float Delay = static_cast<float>(Index) * StepSeconds;
        CMatrix Place = Middle;
        Place.SetColumn(tp::K_MATH::kTranslationColumn, tp::K_MATH::Transform(Middle, { Aside, 0.0f, Ahead }));
        m_Later.push_back({ Place, kEffectSize, Delay });

        const int32_t Kind = Kinds[GameRandom::Get() & 1];
        AppDecalManager::GetInstance().Create(Kind, Place, Delay, AppDecalManager::Option_Small, Draw(kSizes));
    }
}

void HitBlood::Update(float Seconds)
{
    for (LaterEffect& Next : m_Later)
    {
        Next.m_SecondsLeft -= Seconds;

        if (Next.m_SecondsLeft <= 0.0f)
        {
            SetSize(SnowEffectMan::GetInstance().CreateByNumber(kStainEffect, Next.m_Place), Next.m_Size);
        }
    }

    std::erase_if(m_Later, [](const LaterEffect& Next) { return Next.m_SecondsLeft <= 0.0f; });
}

} // namespace snow
